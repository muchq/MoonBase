#include <gtest/gtest.h>
#include <juce_audio_formats/juce_audio_formats.h>

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <memory>
#include <optional>
#include <thread>

#include "domains/media/apps/studio/part.h"
#include "domains/media/apps/studio/session.h"
#include "domains/media/libs/engine/exporter.h"
#include "domains/media/libs/engine/finder.h"
#include "domains/media/libs/engine/scanner.h"
#include "domains/media/libs/engine/testing/screen.h"

#undef Status  // X's, and not ours.

namespace studio {
namespace {

constexpr engine::Tick kBeat = engine::kTicksPerBeat;

juce::File Runfile(const char* variable) {
  return juce::File::getCurrentWorkingDirectory().getChildFile(std::getenv(variable));
}

// The folders to look in: PLUGINS, or where those are that come with this.
juce::FileSearchPath Folders() {
  if (const char* const others = std::getenv("PLUGINS")) return {others};
  juce::FileSearchPath folders;
  for (const auto& path : juce::StringArray::fromTokens(std::getenv("BUNDLED"), false)) {
    const auto bundle = path.upToFirstOccurrenceOf(".vst3", true, false);
    folders.addIfNotAlreadyThere(
        juce::File::getCurrentWorkingDirectory().getChildFile(bundle).getParentDirectory());
  }
  return folders;
}

// What a player does with a plug-in, with each of them, or with those that have ONLY in their
// names.
class OthersTest : public ::testing::Test {
 protected:
  OthersTest() {
    setenv("KEYBOARD", "/dev/null", 1);
    home.deleteRecursively();
    home.createDirectory();
    setenv("HOME", home.getFullPathName().toRawUTF8(), 1);  // Some keep files of their own there.
    juce::VST3PluginFormatHeadless format;
    juce::OwnedArray<juce::PluginDescription> found;
    format.findAllTypesForFile(found, Runfile("EXAMPLE").getFullPathName());
    example = *found[0];
  }
  ~OthersTest() override { home.deleteRecursively(); }

  [[nodiscard]] static bool Until(Session& session, const std::function<bool()>& so,
                                  int seconds = 30) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    while (std::chrono::steady_clock::now() < end) {
      if (so()) return true;
      session.engine().Tick();
      std::this_thread::sleep_for(std::chrono::milliseconds(engine::Engine::kTickMs));
    }
    return false;
  }

  std::unique_ptr<Session> Start(const juce::PluginDescription& plugin) const {
    auto session =
        std::make_unique<Session>(Runfile("SILENT_ENGINE"), home.getChildFile("Untitled.mqstudio"));
    session->SetInstalled({example, plugin});
    return session;
  }

  juce::AudioBuffer<float> Export(const project::Project& song,
                                  const juce::PluginDescription& plugin, juce::String& why) const {
    const auto to = home.getChildFile("out.wav");
    juce::KnownPluginList installed;
    installed.addType(example);
    installed.addType(plugin);
    const auto look = [&](int, const project::Plugin& each) -> Found {
      return {.plugin = project::Find(each, installed)};
    };
    auto order = Place(song, look, 48000, Part::kSong, to);
    std::optional<engine::Exporter::End> end;
    engine::Exporter exporter(Runfile("SILENT_ENGINE"), std::move(order.job),
                              [&](const auto& how) { end = how; });
    for (int i = 0; !end && i < 6000; ++i) {
      exporter.Tick();
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    why = end ? end->how.getErrorMessage() : juce::String("took too long");
    juce::WavAudioFormat format;
    const std::unique_ptr<juce::AudioFormatReader> reader(
        format.createReaderFor(to.createInputStream().release(), true));
    if (reader == nullptr) return {2, 0};
    juce::AudioBuffer<float> audio(2, static_cast<int>(reader->lengthInSamples));
    reader->read(&audio, 0, audio.getNumSamples(), 0, true, true);
    return audio;
  }

  // The furthest that one is from the other, if they are as long.
  static float Apart(const juce::AudioBuffer<float>& one, const juce::AudioBuffer<float>& two) {
    if (one.getNumSamples() != two.getNumSamples()) return 1.0f;
    float apart = 0.0f;
    for (int i = 0; i < one.getNumSamples(); ++i)
      apart = std::max(apart, std::abs(one.getSample(0, i) - two.getSample(0, i)));
    return apart;
  }

  void Try(const juce::PluginDescription& plugin);

  const juce::ScopedJuceInitialiser_GUI juce_;
  const juce::File home = juce::File(::testing::TempDir()).getChildFile("home");
  juce::PluginDescription example;
  engine::testing::Screen screen;
};

void OthersTest::Try(const juce::PluginDescription& plugin) {
  const auto at = juce::Time::getMillisecondCounterHiRes();
  const auto folder = home.getChildFile("Song.mqstudio");
  juce::StringArray notes;
  int id = 91;
  std::optional<std::string> parameter;
  {
    auto session = Start(plugin);
    session->Edit("writing", [&](auto& song) {
      auto& track = song.tracks[0];
      track.instrument = project::Describe(plugin.isInstrument ? plugin : example);
      std::vector<engine::Note> played;
      for (int i = 0; i < 4; ++i)
        played.push_back({i * kBeat, kBeat * 3 / 4, static_cast<std::uint8_t>(48 + 7 * i), 100});
      track.clips = {{.id = 90, .name = "", .length = 4 * kBeat, .notes = played}};
      track.places = {{90, 0, 4 * kBeat}};
      if (!plugin.isInstrument) track.effects = {{.id = 91, .plugin = project::Describe(plugin)}};
      song.loop = engine::Loop{0, 4 * kBeat};
    });
    if (plugin.isInstrument) id = session->track();
    EXPECT_TRUE(Until(*session, [&] { return session->playing() && session->playing(id); }))
        << session->Status();
    EXPECT_EQ(session->Status(), "");
    session->engine().PlaySong(0);
    float peak = 0.0f;
    EXPECT_TRUE(Until(*session, [&] { return (peak = session->engine().TakePeak()) > 0.001f; }))
        << "silent";
    notes.add("live " + juce::String(peak, 3));
    const auto& loaded = session->engine().tracks().at(id);
    notes.add(juce::String(loaded.parameters.size()) + " parameters");
    if (!loaded.parameters.empty()) parameter = loaded.parameters.front().id;
    if (loaded.sidechain) notes.add("sidechain");
    if (loaded.outputs.size() != 2) notes.add(juce::String(loaded.outputs.size()) + " outputs");

    if (plugin.isInstrument) {
      session->ShowEditor();
    } else {
      session->ShowEditor(id);
    }
    EXPECT_TRUE(Until(*session, [&] { return !screen.Titles().empty(); })) << "no window";
    EXPECT_FALSE(Until(
        *session, [&] { return !session->Status().isEmpty(); }, 1))
        << session->Status();
    for (const auto& title : screen.Titles()) {
      const auto [width, height] = screen.SizeOf(title);
      notes.add("window " + juce::String(title) + " " + juce::String(width) + "x" +
                juce::String(height));
      screen.Close(title);
    }
    EXPECT_TRUE(Until(*session, [&] { return screen.Titles().empty(); })) << "stays open";
    EXPECT_EQ(session->Status(), "");
    std::optional<juce::Result> saved;
    session->Save(folder, [&](const auto& how) { saved = how; });
    EXPECT_TRUE(Until(*session, [&] { return saved.has_value(); }));
    EXPECT_TRUE(saved && saved->wasOk());
  }
  {
    auto session = Start(plugin);
    EXPECT_TRUE(session->Open(folder).wasOk());
    if (plugin.isInstrument) id = session->track();
    EXPECT_TRUE(Until(*session, [&] { return session->playing() && session->playing(id); }))
        << session->Status();
    EXPECT_EQ(session->Status(), "") << "reopened";
    EXPECT_FALSE(session->changed());
    session->engine().PlaySong(0);
    EXPECT_TRUE(Until(*session, [&] { return session->engine().TakePeak() > 0.001f; }))
        << "silent once it is open again";
  }
  project::Project song;
  EXPECT_TRUE(project::Open(folder, song).wasOk());
  juce::String why;
  const auto one = Export(song, plugin, why);
  EXPECT_EQ(why, "");
  const auto two = Export(song, plugin, why);
  EXPECT_EQ(why, "");
  EXPECT_GT(one.getMagnitude(0, one.getNumSamples()), 0.001f);
  const float apart = Apart(one, two);
  notes.add("exports " + juce::String(one.getNumSamples() / 48000.0, 1) + " s, " +
            juce::String(apart, 5) + " apart");
  // One that starts out by doing nothing is no fault, but those that come with this do something.
  const bool known = std::getenv("PLUGINS") == nullptr;
  const auto differs = [&](const project::Project& changed, const char* how) {
    const auto other = Apart(one, Export(changed, plugin, why));
    EXPECT_EQ(why, "") << how;
    if (known) {
      EXPECT_GT(other, 2.0f * apart + 0.001f) << how;
    }
    notes.add(juce::String(how) + " " + juce::String(other, 5));
  };
  if (!plugin.isInstrument) {
    auto without = song;
    without.tracks[0].effects.clear();
    differs(without, "without it");
  }
  if (parameter) {
    auto curved = song;
    project::PluginOf(curved, id)->curves[*parameter] = {{0, 0.0f}, {4 * kBeat, 1.0f}};
    differs(curved, "with a curve");
  }
  std::cout << plugin.name << " " << plugin.version << " by " << plugin.manufacturerName << ": "
            << notes.joinIntoString(", ") << " ("
            << juce::String((juce::Time::getMillisecondCounterHiRes() - at) / 1000.0, 1) << " s)"
            << std::endl;
}

TEST_F(OthersTest, AllWork) {
  juce::KnownPluginList list;
  list.setCustomScanner(std::make_unique<engine::Scanner>(Runfile("HELPER")));
  juce::VST3PluginFormatHeadless format;
  const juce::String only = std::getenv("ONLY") ? std::getenv("ONLY") : "";
  engine::FindPlugins(list, format, Folders(), home.getChildFile("found.xml"));
  EXPECT_EQ(list.getBlacklistedFiles().joinIntoString(" "), "");
  EXPECT_GE(list.getNumTypes(), Folders().getNumPaths());
  std::cout << list.getNumTypes() << " found" << std::endl;
  for (const auto& plugin : list.getTypes()) {
    if (!plugin.name.contains(only)) continue;
    SCOPED_TRACE(plugin.name);
    Try(plugin);
  }
}

}  // namespace
}  // namespace studio
