#include <gtest/gtest.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <chrono>
#include <cstdlib>
#include <functional>
#include <memory>
#include <thread>
#include <utility>
#include <vector>

#include "domains/media/apps/studio/answers.h"
#include "domains/media/apps/studio/files.h"
#include "domains/media/apps/studio/session.h"
#include "domains/media/libs/engine/testing/faults.h"
#include "domains/media/libs/project/project.h"

namespace studio {
namespace {

constexpr engine::Tick kBeat = engine::kTicksPerBeat;

juce::File Runfile(const char* variable) {
  return juce::File::getCurrentWorkingDirectory().getChildFile(std::getenv(variable));
}

// The app's own program, run from a script: no screen, and no sound card.
class RenderTest : public ::testing::Test {
 protected:
  void SetUp() override {
    home.deleteRecursively();
    setenv("HOME", home.getFullPathName().toRawUTF8(), 1);
    setenv("KEYBOARD", "/dev/null", 1);
    unsetenv("XDG_CONFIG_HOME");
    unsetenv("DISPLAY");
    for (const auto& [variable, name] : {std::pair("EXAMPLE", "Example"), {"FAULTY", "Faulty"}}) {
      const auto bundle = home.getChildFile(".vst3").getChildFile(name).withFileExtension(".vst3");
      ASSERT_TRUE(Runfile(variable).copyDirectoryTo(bundle));
      juce::OwnedArray<juce::PluginDescription> found;
      format.findAllTypesForFile(found, bundle.getFullPathName());
      ASSERT_EQ(found.size(), 1);
      installed.add(*found[0]);
    }
  }
  void TearDown() override { home.deleteRecursively(); }

  // A tune on the first plug-in and a note under it on the other.
  project::Project Song(int note = 60) const {
    return {.tracks = {Track(1, project::Describe(installed[0]),
                             {{0, kBeat, 60, 100}, {kBeat, kBeat, 67, 80}}),
                       Track(2, project::Describe(installed[1]),
                             {{0, 2 * kBeat, static_cast<std::uint8_t>(note), 100}})},
            .tempo = {{0, 100}, {kBeat, 140}}};
  }
  static project::Track Track(int id, const project::Plugin& plugin,
                              std::vector<engine::Note> notes) {
    return {.name = "Track " + juce::String(id),
            .instrument = plugin,
            .id = id,
            .clips = {{.id = 1, .name = "", .length = 2 * kBeat, .notes = std::move(notes)}},
            .places = {{1, 0, 2 * kBeat}}};
  }
  void Save(const project::Project& project) const {
    ASSERT_TRUE(project::Save(project, song).wasOk());
  }

  struct Run {
    int code;
    juce::String said;
  };
  Run Runs(const juce::StringArray& arguments) const {
    juce::StringArray command{"timeout", "60", Runfile("STUDIO").getFullPathName()};
    command.addArray(arguments);
    juce::ChildProcess process;
    if (!process.start(command)) return {-1, "It never started"};
    const auto said = process.readAllProcessOutput().trim();
    return {process.waitForProcessToFinish(30000) ? static_cast<int>(process.getExitCode()) : -1,
            said};
  }
  Run Renders() const {
    return Runs({"render", song.getFullPathName(), "-o", wav.getFullPathName()});
  }
  int Beside() const {
    return wav.getParentDirectory().getNumberOfChildFiles(juce::File::findFilesAndDirectories);
  }

  static juce::AudioBuffer<float> Read(const juce::File& file) {
    juce::WavAudioFormat format;
    const std::unique_ptr<juce::AudioFormatReader> reader(
        format.createReaderFor(file.createInputStream().release(), true));
    if (reader == nullptr) return {2, 0};
    juce::AudioBuffer<float> audio(2, static_cast<int>(reader->lengthInSamples));
    reader->read(&audio, 0, audio.getNumSamples(), 0, true, true);
    return audio;
  }

  const juce::ScopedJuceInitialiser_GUI juce_;
  const juce::File home = juce::File(::testing::TempDir()).getChildFile("home");
  const juce::File song = home.getChildFile("Song.mqstudio");
  const juce::File wav = home.getChildFile("out/Song.wav");
  juce::VST3PluginFormatHeadless format;
  juce::Array<juce::PluginDescription> installed;
};

TEST_F(RenderTest, WritesTheSamplesThatTheAppExports) {
  Save(Song());
  const auto run = Renders();
  EXPECT_EQ(run.code, 0);
  EXPECT_EQ(run.said, "");
  const auto rendered = Read(wav);

  Answers dialogs;
  dialogs.folder = home.getChildFile("App.wav");
  Session session(Runfile("SILENT_ENGINE"), home.getChildFile("Untitled.mqstudio"));
  Files files(session, dialogs);
  session.SetInstalled(installed);
  ASSERT_TRUE(session.Open(song).wasOk());
  const auto until = [&](const std::function<bool()>& so) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (!so() && std::chrono::steady_clock::now() < end) {
      session.engine().Tick();
      files.Tick();
      std::this_thread::sleep_for(std::chrono::milliseconds(engine::Engine::kTickMs));
    }
    return so();
  };
  ASSERT_TRUE(until([&] {
    session.Select(1);
    const bool one = session.playing();
    session.Select(2);
    return one && session.playing() && session.engine().devices().rate > 0;
  }));
  files.Export(Part::kSong);
  ASSERT_TRUE(until([&] { return dialogs.exports > 0 && dialogs.progress == nullptr; }));
  EXPECT_TRUE(dialogs.asked.isEmpty()) << dialogs.asked[0];
  const auto exported = Read(dialogs.folder);

  EXPECT_GT(rendered.getMagnitude(0, rendered.getNumSamples()), 0.1f);
  EXPECT_TRUE(rendered == exported);
}

TEST_F(RenderTest, NamesAPluginThatIsMissing) {
  auto project = Song();
  project.tracks[1].instrument->name = "Gone";
  project.tracks[1].instrument->id = 1;
  Save(project);
  const auto run = Renders();
  EXPECT_EQ(run.code, 1);
  EXPECT_EQ(run.said, "Track 2 can't play: Gone isn't installed.");
  EXPECT_FALSE(wav.getParentDirectory().exists());

  project.tracks[1].instrument = {};
  Save(project);
  EXPECT_EQ(Renders().said, "Track 2 can't play: it has no instrument.");

  project.tracks[1].places.clear();  // As then there is nothing to miss.
  Save(project);
  EXPECT_EQ(Renders().code, 0);
}

TEST_F(RenderTest, NamesAPluginThatCrashesAndLeavesWhatWasThere) {
  Save(Song(engine::testing::kAborts));
  ASSERT_TRUE(wav.create().wasOk() && wav.replaceWithText("The last one"));
  const auto run = Renders();
  EXPECT_EQ(run.code, 1);
  EXPECT_EQ(run.said, "Faulty crashed.");
  EXPECT_EQ(wav.loadFileAsString(), "The last one");
  EXPECT_EQ(Beside(), 1);
}

TEST_F(RenderTest, WarnsOfWhatIsTooLoud) {
  auto project = Song();
  project.tracks.erase(project.tracks.begin());
  for (int id = 3; id < 7; ++id) {
    project.tracks.push_back(project.tracks[0]);  // Each is at a quarter.
    project.tracks.back().id = id;
  }
  Save(project);
  const auto run = Renders();
  EXPECT_EQ(run.code, 0);
  EXPECT_EQ(run.said, "It is 1.9 dB too loud, so most players will distort it.");
}

TEST_F(RenderTest, SaysWhatIsWrongWithWhatItIsGiven) {
  const auto usage = Runs({"render"});
  EXPECT_EQ(usage.code, 2);
  EXPECT_TRUE(usage.said.startsWith("Usage:")) << usage.said;
  EXPECT_EQ(Runs({"render", song.getFullPathName(), wav.getFullPathName()}).code, 2);

  EXPECT_EQ(Renders().code, 1);  // There is no song.
  EXPECT_TRUE(Renders().said.contains("Song.mqstudio")) << Renders().said;

  Save({.tracks = {}});
  EXPECT_EQ(Renders().code, 1);
  EXPECT_EQ(Renders().said, "There is nothing to render.");

  Save(Song());
  const auto folder = home.getChildFile("empty");
  ASSERT_TRUE(folder.createDirectory().wasOk());
  EXPECT_EQ(Runs({"render", song.getFullPathName(), "-o", folder.getFullPathName()}).code, 1);
  EXPECT_TRUE(folder.isDirectory());
}

}  // namespace
}  // namespace studio
