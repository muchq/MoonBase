#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <optional>
#include <thread>

#include "domains/media/apps/studio/session.h"
#include "domains/media/libs/engine/testing/wav.h"

namespace studio {
namespace {

using engine::testing::Ramp;
using engine::testing::WriteSound;

constexpr engine::Tick kBeat = engine::kTicksPerBeat;

// Of audio tracks, in the song and in the engine that plays them.
class AudioTest : public ::testing::Test {
 protected:
  AudioTest() {
    home.deleteRecursively();
    home.createDirectory();
    session.New();
    session.DeleteTrack();
  }
  ~AudioTest() override { home.deleteRecursively(); }

  static juce::File Program() {
    setenv("KEYBOARD", "/dev/null", 1);
    return juce::File::getCurrentWorkingDirectory().getChildFile(std::getenv("SILENT_ENGINE"));
  }
  // As loud all along, for this many seconds. At the engine's rate, as a sanitizer takes longer to
  // change it than a test waits.
  juce::File Level(const juce::String& name, float level, double seconds = 60.0) const {
    const auto file = home.getChildFile("from").getChildFile(name);
    file.getParentDirectory().createDirectory();
    WriteSound(file, Ramp(static_cast<int>(seconds * 48000), level, 0.0f, 1), 48000);
    return file;
  }
  [[nodiscard]] bool Until(const std::function<bool()>& so, int seconds = 10) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    while (std::chrono::steady_clock::now() < end) {
      if (so()) return true;
      heard->engine().Tick();
      std::this_thread::sleep_for(std::chrono::milliseconds(engine::Engine::kTickMs));
    }
    return false;
  }
  [[nodiscard]] bool Hears(float level) {
    return Until([&] { return std::abs(heard->engine().TakePeak() - level) < 0.01f; });
  }
  juce::Result Save(const juce::File& folder) {
    std::optional<juce::Result> result;
    session.Save(folder, [&](const juce::Result& how) { result = how; });
    EXPECT_TRUE(Until([&] { return result.has_value(); }));
    return result.value_or(juce::Result::fail("It never said"));
  }
  const project::Track& Track(size_t i = 0) const { return session.song().tracks.at(i); }
  // The song's copy of one that was called that, whatever it is called there.
  juce::File Kept(const juce::String& name) const {
    const auto file = project::SoundFile(session.place(), name);
    const auto found = file.getParentDirectory().findChildFiles(
        juce::File::findFiles, false,
        file.getFileNameWithoutExtension() + "*" + file.getFileExtension());
    return found.isEmpty() ? file : found[0];
  }

  const juce::ScopedJuceInitialiser_GUI juce_;
  const juce::File home = juce::File(::testing::TempDir()).getChildFile("audio_test");
  const juce::File untitled = home.getChildFile("Untitled.mqstudio");
  Session session{Program(), untitled};
  Session* heard = &session;  // Which of them is listened to.
};

TEST_F(AudioTest, AFileIsHeardOnATrackOfItsOwnWhereverItGoes) {
  const auto pad = Level("Pad.wav", 0.5f);
  session.AddSounds({pad}, 0, 0);
  ASSERT_EQ(session.song().tracks.size(), 1u);
  EXPECT_TRUE(Track().audio);
  EXPECT_EQ(Track().name, "Pad");
  EXPECT_EQ(Track().clips[0].name, "Pad");
  EXPECT_EQ(Track().clips[0].audio, (project::Audio{Kept("Pad.wav").getFileName(), 60.0}));
  EXPECT_EQ(Track().places, (std::vector<project::Place>{
                                {.clip = Track().clips[0].id, .start = 0, .length = 120 * kBeat}}));
  ASSERT_TRUE(pad.deleteFile());  // As the song has a copy.
  session.engine().PlaySong(0);
  EXPECT_TRUE(Hears(0.5f));
  EXPECT_EQ(session.Status(), "");
  EXPECT_EQ(session.undoes(), "Add Pad");
  session.Undo();
  EXPECT_TRUE(Hears(0.0f));
  session.Redo();
  EXPECT_TRUE(Hears(0.5f));
}

// Of which the engine holds only what is near where the song plays.
TEST_F(AudioTest, ALongFileHasNoGapWhereverItIsPlayedFrom) {
  session.Edit("Set Tempo", [](auto& song) { song.tempo = {{0, 60}}; });
  session.AddSounds({Level("Pad.wav", 0.5f)}, 0, 0);
  auto& engine = session.engine();
  engine.PlaySong(0);
  ASSERT_TRUE(Hears(0.5f));
  engine.TakeLacked();
  constexpr double kFrom = 30 * kBeat;
  engine.PlaySong(kFrom);
  ASSERT_TRUE(Until([&] { return engine.position() > kFrom + 6 * kBeat; }, 30));
  EXPECT_FALSE(engine.TakeLacked());
  EXPECT_TRUE(Hears(0.5f));
  // 18 seconds into the file, from 36.
  session.Edit("Set Tempo", [](auto& song) { song.tempo = {{0, 120}}; });
  ASSERT_TRUE(Until([&] { return engine.position() > kFrom + 9 * kBeat; }, 30));
  EXPECT_FALSE(engine.TakeLacked());
}

TEST_F(AudioTest, SeveralAreATrackEachOrOneAfterAnotherOnOneOfAudio) {
  const auto a = Level("A.wav", 0.5f, 1.0), b = Level("B.wav", 0.25f, 0.5);
  session.AddSounds({a, b}, 0, kBeat);
  ASSERT_EQ(session.song().tracks.size(), 2u);
  EXPECT_EQ(Track(0).places[0].start, kBeat);
  EXPECT_EQ(Track(1).places[0].start, kBeat);
  EXPECT_EQ(session.undoes(), "Add 2 Audio Clips");
  session.AddSounds({b, a}, Track(0).id, 8 * kBeat);
  ASSERT_EQ(session.song().tracks.size(), 2u);
  ASSERT_EQ(Track(0).places.size(), 3u);
  EXPECT_EQ(Track(0).places[1].start, 8 * kBeat);
  EXPECT_EQ(Track(0).places[2].start, 9 * kBeat);
  session.Undo();
  EXPECT_EQ(Track(0).places.size(), 1u);
}

TEST_F(AudioTest, ATrackOfNotesGetsNoneButANewOneDoes) {
  session.AddTrack();
  session.AddSounds({Level("A.wav", 0.5f, 1.0)}, session.track(), 0);
  ASSERT_EQ(session.song().tracks.size(), 2u);
  EXPECT_TRUE(Track(0).places.empty());
  EXPECT_TRUE(Track(1).audio);
}

TEST_F(AudioTest, SaysWhatItCannotReadAndAddsTheRest) {
  const auto text = home.getChildFile("Notes.txt");
  ASSERT_TRUE(text.replaceWithText("not a sound"));
  session.AddSounds({text}, 0, 0);
  EXPECT_TRUE(session.song().tracks.empty());
  EXPECT_EQ(session.Alert(), "Notes.txt isn't a WAV or AIFF file");
  EXPECT_FALSE(Kept("Notes.txt").exists());
  session.AddSounds({text, Level("A.wav", 0.5f, 1.0)}, 0, 0);
  EXPECT_EQ(session.song().tracks.size(), 1u);
  EXPECT_EQ(session.Alert(), "Notes.txt isn't a WAV or AIFF file");
  session.Undo();
  EXPECT_EQ(session.Alert(), "");
}

TEST_F(AudioTest, NothingGoesPastWhereASongEnds) {
  session.AddSounds({Level("A.wav", 0.5f, 1.0)}, 0, project::kLongest);
  ASSERT_EQ(session.song().tracks.size(), 1u);
  EXPECT_EQ(Track().places[0].start + Track().places[0].length, project::kLongest);
}

TEST_F(AudioTest, AnEmptyTrackTakesNoInstrument) {
  session.AddAudioTrack();
  EXPECT_TRUE(Track().audio);
  EXPECT_EQ(Track().name, "Audio 1");
  EXPECT_EQ(session.Status(), "");
  juce::PluginDescription plugin;
  plugin.name = "Any";
  plugin.isInstrument = true;
  session.SetInstalled({plugin});
  session.SetInstrument(plugin);
  EXPECT_FALSE(Track().instrument);
}

TEST_F(AudioTest, ASongSavedElsewhereTakesThemWithIt) {
  session.AddSounds({Level("Pad.wav", 0.5f)}, 0, 0);
  session.AddSounds({Level("Gone.wav", 0.25f)}, 0, 0);
  session.Undo();  // Redo still needs that one.
  const auto song = home.getChildFile("Song.mqstudio"), copy = home.getChildFile("Copy.mqstudio");
  ASSERT_TRUE(Save(song).wasOk());
  EXPECT_FALSE(untitled.getChildFile("audio").exists());
  ASSERT_TRUE(Save(copy).wasOk());
  ASSERT_TRUE(song.deleteRecursively());
  session.engine().PlaySong(0);
  EXPECT_TRUE(Hears(0.5f));
  session.Redo();
  EXPECT_TRUE(Hears(0.75f));
  EXPECT_EQ(session.Alert(), "");
  ASSERT_TRUE(session.Open(copy).wasOk());
  session.engine().PlaySong(0);
  EXPECT_TRUE(Hears(0.5f));
}

TEST_F(AudioTest, WhatCannotBeCopiedIsNotSaved) {
  session.AddSounds({Level("Pad.wav", 0.5f)}, 0, 0);
  const auto song = home.getChildFile("Song.mqstudio");
  ASSERT_TRUE(song.createDirectory().wasOk());
  ASSERT_TRUE(song.getChildFile("audio").create().wasOk());  // A file in the way.
  EXPECT_TRUE(Save(song).failed());
  EXPECT_TRUE(session.changed());
  EXPECT_TRUE(Kept("Pad.wav").existsAsFile());
  EXPECT_FALSE(song.getChildFile("project.json").exists());
}

TEST_F(AudioTest, WorkThatIsRecoveredHasThemAndWhatIsLeftHasNone) {
  session.AddSounds({Level("Pad.wav", 0.5f)}, 0, 0);
  session.Autosave();
  session.Settle();
  {
    Session other(Program(), untitled);
    ASSERT_TRUE(other.Recover(untitled).wasOk());
    EXPECT_EQ(other.Alert(), "");
  }
  session.Undo();
  session.Autosave();
  session.Settle();
  EXPECT_TRUE(Kept("Pad.wav").existsAsFile());  // For Redo.
  session.New();
  EXPECT_FALSE(Kept("Pad.wav").exists());
  session.AddSounds({Level("Pad.wav", 0.5f)}, 0, 0);
  session.Discard();
  EXPECT_FALSE(Kept("Pad.wav").exists());
}

// Or can't be read, as while something still copies it.
TEST_F(AudioTest, SaysWhichFileItCannotReadAndPlaysItOnceItCan) {
  session.AddSounds({Level("Pad.wav", 0.5f)}, 0, 0);
  const auto song = home.getChildFile("Song.mqstudio");
  ASSERT_TRUE(Save(song).wasOk());
  const auto kept = Kept("Pad.wav"), aside = home.getChildFile("Aside.wav");
  ASSERT_TRUE(kept.moveFileTo(aside));
  for (const bool there : {false, true}) {
    SCOPED_TRACE(there);
    if (there) ASSERT_TRUE(kept.replaceWithText("RIFF"));
    Session other(Program(), home.getChildFile("Other.mqstudio"));
    heard = &other;
    ASSERT_TRUE(other.Open(song).wasOk());
    EXPECT_EQ(other.Alert(), "Can't read " + kept.getFileName());
    other.engine().PlaySong(0);
    // For as long as it takes to have tried.
    EXPECT_FALSE(Until([&] { return other.engine().TakePeak() > 0.01f; }, 1));
    int changes = 0;
    other.on_change = [&] { ++changes; };
    ASSERT_TRUE(aside.copyFileTo(kept));
    other.Tick();
    EXPECT_EQ(other.Alert(), "");
    EXPECT_GE(changes, 1);
    EXPECT_TRUE(Hears(0.5f));
    ASSERT_TRUE(kept.deleteFile());
    other.Tick();
    EXPECT_EQ(other.Alert(), "Can't read " + kept.getFileName());
    changes = 0;
    other.Tick();
    EXPECT_EQ(changes, 0);
    heard = &session;
  }
}

TEST_F(AudioTest, ANewFileIsNeverTakenForAnOldOne) {
  session.AddSounds({Level("Pad.wav", 0.5f)}, 0, 0);
  const auto song = home.getChildFile("Song.mqstudio");
  ASSERT_TRUE(Save(song).wasOk());
  const auto kept = Kept("Pad.wav");
  ASSERT_TRUE(kept.deleteFile());
  session.Tick();
  ASSERT_NE(session.Alert(), "");
  session.AddSounds({Level("Pad.wav", 0.25f)}, 0, 0);
  EXPECT_FALSE(kept.exists());
  session.Undo();  // As a refusal would be said first.
  EXPECT_NE(session.Alert(), "");
}

TEST_F(AudioTest, ASongThatIsNotReplacedAfterAllSoundsAsItDid) {
  const auto song = home.getChildFile("Song.mqstudio");
  session.AddSounds({Level("Pad.wav", 0.5f)}, 0, 0);
  ASSERT_TRUE(Save(song).wasOk());
  session.New();
  session.DeleteTrack();
  session.AddSounds({Level("Pad.wav", 0.25f)}, 0, 0);
  // It can copy its sounds there, but then not write itself.
  ASSERT_TRUE(song.getChildFile("autosave.json").createDirectory().wasOk());
  ASSERT_TRUE(song.getChildFile("autosave.json").getChildFile("in the way").create().wasOk());
  EXPECT_TRUE(Save(song).failed());
  ASSERT_TRUE(song.getChildFile("autosave.json").deleteRecursively());
  ASSERT_TRUE(session.Open(song).wasOk());
  session.engine().PlaySong(0);
  EXPECT_TRUE(Hears(0.5f));
}

// As those of one that was thrown away, or that crashed before it was ever kept.
TEST_F(AudioTest, ASongTakesNoSoundsThatItNeverHad) {
  ASSERT_TRUE(project::SoundFile(untitled, "Old.wav").create().wasOk());
  session.AddSounds({Level("Pad.wav", 0.5f)}, 0, 0);
  const auto song = home.getChildFile("Song.mqstudio");
  ASSERT_TRUE(Save(song).wasOk());
  EXPECT_FALSE(project::SoundFile(song, "Old.wav").exists());
}

TEST_F(AudioTest, AnotherTempoCutsNothingOff) {
  session.AddSounds({Level("A.wav", 0.5f, 1.0)}, 0, 0);
  const int group = session.NewGroup();
  for (const double bpm : {173.0, 240.0})
    session.Edit("Set Tempo", [&](auto& song) { song.tempo = {{0, bpm}}; }, group);
  EXPECT_EQ(Track().places[0].length, 4 * kBeat);
  session.Undo();
  EXPECT_EQ(Track().places[0].length, 2 * kBeat);
}

}  // namespace
}  // namespace studio
