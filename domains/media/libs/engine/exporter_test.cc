#include "domains/media/libs/engine/exporter.h"

#include <gtest/gtest.h>
#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <functional>
#include <memory>
#include <optional>
#include <thread>
#include <utility>

#include "domains/media/libs/engine/messages.h"
#include "domains/media/libs/engine/testing/faults.h"

namespace engine {
namespace {

constexpr Tick kBeat = kTicksPerBeat;

juce::File Runfile(const char* variable) {
  return juce::File::getCurrentWorkingDirectory().getChildFile(std::getenv(variable));
}

class ExporterTest : public ::testing::Test {
 protected:
  void SetUp() override {
    folder.deleteRecursively();
    ASSERT_TRUE(folder.createDirectory().wasOk());
    juce::VST3PluginFormatHeadless format;
    juce::OwnedArray<juce::PluginDescription> found;
    format.findAllTypesForFile(found, Runfile("FAULTY").getFullPathName());
    ASSERT_EQ(found.size(), 1);
    plugin = *found[0];
    found.clear();
    format.findAllTypesForFile(found, Runfile("FAULTY_EFFECT").getFullPathName());
    ASSERT_EQ(found.size(), 1);
    effect = *found[0];
    found.clear();
    format.findAllTypesForFile(found, Runfile("MODULATOR").getFullPathName());
    ASSERT_EQ(found.size(), 1);
    modulator = *found[0];
  }
  void TearDown() override {
    exporter.reset();
    folder.deleteRecursively();
  }

  // The settings that it saves at this level.
  juce::MemoryBlock Saved(float level) const { return Saved(plugin, level); }
  static juce::MemoryBlock Saved(const juce::PluginDescription& of, float level,
                                 float late = 0.0f) {
    juce::VST3PluginFormatHeadless format;
    juce::String error;
    const auto made = format.createInstanceFromDescription(of, 48000, 480, error);
    EXPECT_NE(made, nullptr) << error;
    made->getParameters()[0]->setValue(level);
    if (late > 0) made->getParameters()[1]->setValue(late);
    juce::AudioBuffer<float> audio(2, 480);
    juce::MidiBuffer midi;
    made->prepareToPlay(48000, 480);
    made->processBlock(audio, midi);
    juce::MemoryBlock settings;
    made->getStateInformation(settings);
    return settings;
  }
  Job::Track Track(int note = 60, float level = 0.5f) const {
    return {plugin, Saved(level), {{0, kBeat, static_cast<std::uint8_t>(note), 100}}};
  }
  Job One(const Job::Track& track) const {
    return {.tracks = {track}, .outputs = {{song}}, .to = 2 * kBeat};
  }
  void Start(const Job& job, juce::RelativeTime patience = juce::RelativeTime::seconds(30),
             const juce::File& program = Runfile("HELPER")) {
    end.reset();
    exporter = std::make_unique<Exporter>(
        program, job,
        [this](const Exporter::End& how) {
          end = how;
          exporter.reset();
        },
        patience);
  }
  [[nodiscard]] bool Until(const std::function<bool()>& so, int seconds = 30) {
    const auto last = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    while (std::chrono::steady_clock::now() < last) {
      if (so()) return true;
      if (exporter) exporter->Tick();
      std::this_thread::sleep_for(std::chrono::milliseconds(Exporter::kTickMs));
    }
    return false;
  }
  // What went wrong, or nothing.
  juce::String Ends() {
    if (!Until([&] { return end.has_value(); })) return "It never ended";
    return end->how.getErrorMessage();
  }
  int Files() const { return folder.getNumberOfChildFiles(juce::File::findFilesAndDirectories); }
  static float LevelAt(const juce::File& file, int sample) {
    juce::WavAudioFormat wav;
    const std::unique_ptr<juce::AudioFormatReader> reader(
        wav.createReaderFor(file.createInputStream().release(), true));
    if (reader == nullptr) return -1.0f;
    juce::AudioBuffer<float> audio(2, 1);
    reader->read(&audio, 0, 1, sample, true, true);
    return audio.getSample(0, 0);
  }

  const juce::ScopedJuceInitialiser_GUI juce_;
  const juce::File folder = juce::File(::testing::TempDir()).getChildFile("exporter");
  const juce::File song = folder.getChildFile("Song.wav");
  juce::PluginDescription plugin, effect, modulator;
  std::unique_ptr<Exporter> exporter;
  std::optional<Exporter::End> end;
};

TEST_F(ExporterTest, WritesTheSongWithEachPluginsSettings) {
  ASSERT_TRUE(song.replaceWithText("The last one"));
  auto job = One(Track(60, 0.5f));
  job.tracks.push_back(Track(60, 0.75f));
  Start(job);
  EXPECT_EQ(Ends(), "");
  EXPECT_NEAR(LevelAt(song, 12000), 1.25f, 1e-4f);
  EXPECT_EQ(LevelAt(song, 36000), 0.0f);
  EXPECT_NEAR(end->peak, 1.25f, 1e-4f);
  EXPECT_EQ(Files(), 1);
}

TEST_F(ExporterTest, WritesEachTrackInAFolderThatItMakes) {
  const auto inside = folder.getChildFile("Song tracks");
  Start({.tracks = {Track(60, 0.5f), Track(60, 0.75f)},
         .outputs = {{inside.getChildFile("1.wav"), 1}, {inside.getChildFile("2.wav"), 2}},
         .to = kBeat});
  EXPECT_EQ(Ends(), "");
  EXPECT_NEAR(LevelAt(inside.getChildFile("1.wav"), 12000), 0.5f, 1e-4f);
  EXPECT_NEAR(LevelAt(inside.getChildFile("2.wav"), 12000), 0.75f, 1e-4f);
  EXPECT_EQ(inside.getNumberOfChildFiles(juce::File::findFilesAndDirectories), 2);
}

TEST_F(ExporterTest, WritesWhatComesOutOfTheEffects) {
  auto job = One(Track(60, 0.5f));
  job.tracks.push_back(Track(60, 0.75f));
  job.tracks[1].effects = {{effect, {}}};
  job.effects = {{effect, {}}};
  Start(job);
  EXPECT_EQ(Ends(), "");
  EXPECT_NEAR(LevelAt(song, 12000), (0.5f + 0.375f) / 2, 1e-4f);
}

TEST_F(ExporterTest, AnyModulatorMovesOthers) {
  auto job = One(Track(60, 0.5f));
  job.tracks.push_back({.plugin = modulator, .settings = {}, .notes = {}, .signals = true});
  job.tracks[0].curves.signals = {{2, 3, Signal::To::kVolume, {}, -1.0f}};
  Start(job);
  EXPECT_EQ(Ends(), "");
  EXPECT_NEAR(LevelAt(song, 12000), 0.5f * juce::Decibels::decibelsToGain(-16.5f), 1e-4f);
}

TEST_F(ExporterTest, BeginsInTimeWithAnEffectThatIsLate) {
  auto job = One(Track(60, 0.5f));
  job.effects = {{effect, Saved(effect, 0.5f, 0.5f)}};
  Start(job);
  EXPECT_EQ(Ends(), "");
  EXPECT_NEAR(LevelAt(song, 0), 0.25f, 1e-4f);
  EXPECT_NEAR(LevelAt(song, 23000), 0.25f, 1e-4f);
  EXPECT_EQ(LevelAt(song, 25000), 0.0f);
}

TEST_F(ExporterTest, SaysWhichEffectEndedIt) {
  auto job = One(Track(60, 0.95f));
  job.tracks.push_back(Track(60, 0.0f));
  job.effects = {{effect, {}}};
  Start(job);
  EXPECT_EQ(Ends(), effect.name + " crashed");
  effect.fileOrIdentifier = "/nowhere.vst3";
  job.tracks[0].effects = {{effect, {}}};
  Start(job);
  EXPECT_TRUE(Ends().startsWith(effect.name + " failed to load: "));
}

TEST_F(ExporterTest, TakesAwayWhatWasThereOfATrackThatAddsNothing) {
  const auto file = [&](int i) { return folder.getChildFile(juce::String(i) + ".wav"); };
  for (const int i : {1, 2, 3, 5, 6}) ASSERT_TRUE(file(i).replaceWithText("The last one"));
  auto quiet = Track();
  quiet.notes.clear();
  Start({.tracks = {quiet, Track(), quiet},
         .outputs = {{file(1), 1}, {file(2), 2}, {file(3), 3}, {file(4), 1}},
         .gone = {file(5), file(7)},
         .to = kBeat});
  EXPECT_EQ(Ends(), "");
  EXPECT_NEAR(LevelAt(file(2), 12000), 0.5f, 1e-4f);
  EXPECT_EQ(file(6).loadFileAsString(), "The last one");  // Which isn't one of them.
  EXPECT_EQ(Files(), 2);
}

class ExporterFaultTest : public ExporterTest,
                          public ::testing::WithParamInterface<std::pair<int, const char*>> {};
INSTANTIATE_TEST_SUITE_P(Notes, ExporterFaultTest,
                         ::testing::Values(std::pair(testing::kAborts, "Faulty crashed"),
                                           std::pair(testing::kExits, "Faulty crashed"),
                                           std::pair(testing::kOverflowsTheStack, "Faulty crashed"),
                                           std::pair(testing::kHangs, "Faulty stopped responding"),
                                           std::pair(testing::kIsKilled,
                                                     "The renderer quit unexpectedly")));

TEST_P(ExporterFaultTest, SaysWhichPluginEndedItAndLeavesWhatWasThere) {
  const auto& [note, why] = GetParam();
  ASSERT_TRUE(song.replaceWithText("The last one"));
  auto job = One(Track());
  job.tracks.push_back(Track(note));
  for (const auto* const deep : {"New/today/Song.wav", "New/tomorrow/Song.wav"})
    job.outputs.push_back({folder.getChildFile(deep)});
  Start(job, juce::RelativeTime::seconds(2));
  EXPECT_EQ(Ends(), why);
  EXPECT_EQ(song.loadFileAsString(), "The last one");
  EXPECT_EQ(Files(), 1);
}

TEST_F(ExporterTest, SaysWhichPluginCannotBeLoaded) {
  auto gone = Track();
  gone.plugin.name = "Gone";
  gone.plugin.fileOrIdentifier = "/nonexistent/Gone.vst3";
  auto job = One(Track());
  job.tracks.push_back(gone);
  Start(job);
  EXPECT_TRUE(Ends().startsWith("Gone failed to load: "));
  Start(One(Track(60, testing::kDeadlyLevel)));
  EXPECT_EQ(Ends(), "Faulty crashed");
  EXPECT_EQ(Files(), 0);
}

// There are two of it, so its code alone is nobody's.
TEST_F(ExporterTest, BlamesOneThatIsStuckAsItLoads) {
  auto job = One(Track());
  job.tracks.push_back(Track(60, testing::kSlowLevel));
  Start(job, juce::RelativeTime::seconds(1));
  EXPECT_EQ(Ends(), "Faulty stopped responding");
}

TEST_F(ExporterTest, SaysHowFarItIsAndCanBeCancelled) {
  auto job = One(Track(testing::kFallsBehind));  // So that it takes a while.
  job.to = 200 * kBeat;
  Start(job);
  EXPECT_EQ(exporter->progress, 0.0);
  EXPECT_TRUE(Until([&] { return exporter->progress > 0.0; }));
  EXPECT_LT(exporter->progress, 0.5);
  EXPECT_EQ(Files(), 1);
  exporter.reset();
  EXPECT_EQ(Files(), 0);
  EXPECT_FALSE(end);
}

TEST_F(ExporterTest, SaysWhenItCannotWriteOrStart) {
  auto job = One(Track());
  job.outputs[0].file = juce::File("/dev/null/Song.wav");
  Start(job);
  EXPECT_TRUE(Ends().contains("/dev/null/Song.wav")) << Ends();
  // It made none of these, so it takes none away.
  const auto link = folder.getChildFile("Unplugged");
  ASSERT_TRUE(folder.getChildFile("Nowhere").createSymbolicLink(link, false));
  job.outputs[0].file = link.getChildFile("Song.wav");
  Start(job);
  EXPECT_TRUE(Ends().contains("Unplugged")) << Ends();
  EXPECT_TRUE(link.isSymbolicLink());
  ASSERT_TRUE(link.deleteFile());
  ASSERT_TRUE(song.createDirectory().wasOk());
  ASSERT_TRUE(song.getChildFile("In the way").create().wasOk());
  Start(One(Track()));
  EXPECT_TRUE(Ends().contains(song.getFullPathName())) << Ends();
  EXPECT_EQ(Files(), 1);
  Start(One(Track()), juce::RelativeTime::seconds(30), juce::File("/nonexistent/helper"));
  EXPECT_EQ(Ends(), "The renderer couldn't start");
}

TEST_F(ExporterTest, ReplacesAllOfThemOrNone) {
  const auto file = [&](int number) { return folder.getChildFile(juce::String(number) + ".wav"); };
  ASSERT_TRUE(file(1).replaceWithText("The last one"));
  ASSERT_TRUE(file(3).getChildFile("In the way").create().wasOk());
  Job job{.to = kBeat};
  for (int i = 1; i <= 4; ++i) job.outputs.push_back({file(i)});
  ASSERT_TRUE(file(5).replaceWithText("The last one"));
  job.gone = {file(5)};
  Start(job);
  EXPECT_TRUE(Ends().contains(file(3).getFullPathName())) << Ends();
  EXPECT_EQ(file(1).loadFileAsString(), "The last one");
  EXPECT_EQ(file(5).loadFileAsString(), "The last one");
  EXPECT_EQ(Files(), 3);
  ASSERT_TRUE(file(3).deleteRecursively());
  Start(job);
  EXPECT_EQ(Ends(), "");
  EXPECT_EQ(LevelAt(file(1), 0), 0.0f);
  EXPECT_EQ(Files(), 4);
}

// As settings can be large, and the message thread has a window to draw.
TEST_F(ExporterTest, NeitherStartingNorCancellingWaitsForAllOfTheSettings) {
  using Clock = std::chrono::steady_clock;
  auto starts = Clock::duration::max(), cancels = starts, packs = starts;
  auto large = Track();
  large.settings.setSize(std::size_t{80} << 20, true);
  const auto job = One(large);
  for (int i = 0; i < 5; ++i) {
    auto own = job;
    const auto start = Clock::now();
    auto cancelled =
        std::make_unique<Exporter>(Runfile("HELPER"), std::move(own), [](const Exporter::End&) {});
    const auto started = Clock::now();
    cancelled.reset();
    const auto ended = Clock::now();
    EXPECT_GT(Pack({Kind::kRender, 0, Write(job)}).getSize(), large.settings.getSize());
    starts = std::min(starts, started - start);
    cancels = std::min(cancels, ended - started);
    packs = std::min(packs, Clock::now() - ended);
  }
  EXPECT_LT(starts, packs / 3);
  EXPECT_LT(cancels, packs / 3);
}

TEST_F(ExporterTest, MayTakeLongerThanAnyOfItsSteps) {
  auto job = One(Track(testing::kFallsBehind));
  job.to = 7 * kBeat;  // Five seconds of it.
  Start(job, juce::RelativeTime::seconds(2));
  EXPECT_EQ(Ends(), "");
}

TEST_F(ExporterTest, TellsThePluginsTheRate) {
  auto job = One(Track());
  job.rate = 44100;  // At which this one is silent.
  Start(job);
  EXPECT_EQ(Ends(), "");
  EXPECT_EQ(LevelAt(song, 12000), 0.0f);
}

TEST_F(ExporterTest, TellsThePluginsThatNobodyWaits) {
  Start(One(Track(testing::kSoundsOffline)));
  EXPECT_EQ(Ends(), "");
  EXPECT_NEAR(LevelAt(song, 12000), 0.5f, 1e-4f);
}

// Nothing of a plug-in that goes wrong once its work is done.
TEST_F(ExporterTest, NeedsNoPluginToGoWell) {
  Start(One(Track(testing::kAbortsAsItGoes)));
  EXPECT_EQ(Ends(), "");
}

}  // namespace
}  // namespace engine
