#include <gtest/gtest.h>
#include <juce_audio_formats/juce_audio_formats.h>

#include <chrono>
#include <cstdlib>
#include <functional>
#include <memory>
#include <thread>

#include "domains/media/apps/studio/answers.h"
#include "domains/media/apps/studio/files.h"
#include "domains/media/apps/studio/part.h"
#include "domains/media/apps/studio/session.h"
#include "domains/media/libs/engine/testing/faults.h"
#include "domains/media/libs/engine/testing/wav.h"

namespace studio {
namespace {

namespace faults = engine::testing;
constexpr engine::Tick kBeat = engine::kTicksPerBeat;
constexpr int kBlock = 512;          // What the plug-in here changes its level by.
constexpr int kBeatSamples = 24000;  // At 120, and at the 48,000 of the output that it plays to.

juce::File Runfile(const char* variable) {
  return juce::File::getCurrentWorkingDirectory().getChildFile(std::getenv(variable));
}

class ExportTest : public ::testing::Test {
 protected:
  ExportTest() {
    setenv("KEYBOARD", "/dev/null", 1);
    home.deleteRecursively();
    home.createDirectory();
    juce::VST3PluginFormatHeadless format;
    juce::OwnedArray<juce::PluginDescription> found;
    format.findAllTypesForFile(found, Runfile("FAULTY").getFullPathName());
    faulty = *found[0];
    found.clear();
    format.findAllTypesForFile(found, Runfile("FAULTY_EFFECT").getFullPathName());
    effect = *found[0];
    dialogs.folder = wav;
    Open();
  }
  ~ExportTest() override {
    EXPECT_TRUE(dialogs.answers.empty());
    files.reset();
    session.reset();
    home.deleteRecursively();
  }

  void Open() {
    files.reset();
    session =
        std::make_unique<Session>(Runfile("SILENT_ENGINE"), home.getChildFile("Untitled.mqstudio"));
    files = std::make_unique<Files>(*session, dialogs);
    session->SetInstalled({faulty, effect});
    session->SetInstrument(faulty);
  }
  // Plays the faulty one, and is chosen.
  void AddTrack() {
    session->AddTrack();
    session->SetInstrument(faulty);
  }
  // Has no instrument, and is chosen.
  void AddBareTrack(const juce::String& name) {
    session->Edit("adding", [&, id = session->NewId()](auto& song) {
      song.tracks.push_back({.name = name, .instrument = {}, .id = id});
    });
  }
  // One note of a beat on the chosen track, in a clip of two.
  void Write(engine::Tick at, int note = 60) {
    const int track = session->track(), clip = session->NewId();
    session->Edit("writing", [=](auto& song) {
      auto& on = *project::Find(song, track);
      on.clips.push_back(
          {.id = clip,
           .name = "",
           .length = 2 * kBeat,
           .notes = std::vector<engine::Note>{{0, kBeat, static_cast<std::uint8_t>(note), 100}}});
      on.places.push_back({clip, at, 2 * kBeat});
    });
  }
  [[nodiscard]] bool Until(const std::function<bool()>& so, int seconds = 30) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    while (std::chrono::steady_clock::now() < end) {
      if (so()) return true;
      session->engine().Tick();
      files->Tick();
      std::this_thread::sleep_for(std::chrono::milliseconds(engine::Engine::kTickMs));
    }
    return false;
  }
  [[nodiscard]] bool Playing() {
    return Until([&] { return session->playing() && session->engine().devices().rate > 0; });
  }
  // Until it has ended, one way or another.
  void Export(Part part, engine::Loop selection = {}) {
    const int before = dialogs.exports;
    files->Export(part, selection);
    ASSERT_TRUE(Until([&] { return dialogs.exports > before; }));
    ASSERT_TRUE(Until([&] { return dialogs.progress == nullptr; }));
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
  static float At(const juce::AudioBuffer<float>& audio, int sample) {
    return sample < audio.getNumSamples() ? audio.getSample(0, sample) : -1.0f;
  }

  const juce::ScopedJuceInitialiser_GUI juce_;
  const juce::File home = juce::File(::testing::TempDir()).getChildFile("home");
  const juce::File wav = home.getChildFile("Song.wav");
  juce::PluginDescription faulty, effect;
  Answers dialogs;
  std::unique_ptr<Session> session;
  std::unique_ptr<Files> files;
};

TEST_F(ExportTest, WritesTheSongWithItsLatestSound) {
  Write(kBeat);
  ASSERT_TRUE(Playing());
  // It doesn't say that it has changed, so it has to be asked.
  session->Play(juce::MidiMessage::noteOn(1, faults::kTurnsQuietly, juce::uint8{100}));
  dialogs.folder = home.getChildFile("Song");  // It gets its extension.
  ASSERT_TRUE(Until([&] { return session->playing(); }));
  EXPECT_FALSE(Until([] { return false; }, 1));
  Export(Part::kSong);
  EXPECT_EQ(dialogs.suggested.getFileName(), "Untitled.wav");
  EXPECT_EQ(dialogs.exporting, "Exporting Song");
  EXPECT_TRUE(dialogs.asked.isEmpty()) << dialogs.asked[0];
  const auto audio = Read(wav);
  EXPECT_EQ(At(audio, kBeatSamples - kBlock), 0.0f);
  EXPECT_NEAR(At(audio, kBeatSamples), 0.75f, 1e-4f);
  EXPECT_EQ(At(audio, 2 * kBeatSamples + kBlock), 0.0f);
  EXPECT_GT(audio.getNumSamples(), 4 * kBeatSamples);  // It rings out.
}

TEST_F(ExportTest, WritesTheLoopAsLongAsItIs) {
  Write(kBeat);
  EXPECT_FALSE(Has(session->song(), Part::kLoop));
  session->Edit("Turn On Loop", [](auto& song) { song.loop = engine::Loop{kBeat, 2 * kBeat}; });
  EXPECT_TRUE(Has(session->song(), Part::kLoop));
  ASSERT_TRUE(Playing());
  AddBareTrack("Later");  // Nothing of it would be missing.
  Write(2 * kBeat);
  Export(Part::kLoop);
  EXPECT_TRUE(dialogs.asked.isEmpty()) << dialogs.asked[0];
  EXPECT_EQ(dialogs.suggested.getFileName(), "Untitled loop.wav");
  const auto audio = Read(wav);
  EXPECT_EQ(audio.getNumSamples(), kBeatSamples);
  EXPECT_NEAR(At(audio, 0), 0.25f, 1e-4f);
}

TEST_F(ExportTest, WritesASelectionAsLongAsItIsAndLeavesTheLoop) {
  Write(kBeat);
  constexpr engine::Loop kLoop{0, 8 * kBeat};
  session->Edit("Turn On Loop", [&](auto& song) { song.loop = kLoop; });
  EXPECT_FALSE(Has(session->song(), Part::kSelection));
  constexpr engine::Loop kSelection{kBeat / 2, 5 * kBeat};  // The song ends before that.
  EXPECT_TRUE(Has(session->song(), Part::kSelection, kSelection));
  ASSERT_TRUE(Playing());
  Export(Part::kSelection, kSelection);
  EXPECT_TRUE(dialogs.asked.isEmpty()) << dialogs.asked[0];
  EXPECT_EQ(dialogs.suggested.getFileName(), "Untitled selection.wav");
  const auto audio = Read(wav);
  EXPECT_EQ(audio.getNumSamples(), 9 * kBeatSamples / 2);
  EXPECT_EQ(At(audio, kBeatSamples / 2 - kBlock), 0.0f);
  EXPECT_NEAR(At(audio, kBeatSamples / 2), 0.25f, 1e-4f);
  EXPECT_EQ(session->song().loop, kLoop);
  EXPECT_EQ(session->undoes(), "Turn On Loop");
  dialogs.answers = {"Replace"};
  Export(Part::kSelection, {kBeat, 2 * kBeat});
  EXPECT_EQ(Read(wav).getNumSamples(), kBeatSamples);
}

TEST_F(ExportTest, HasWhatIsHeldWhereItBegins) {
  Write(0);
  ASSERT_TRUE(Playing());
  AddBareTrack("Bare");
  Write(0);
  dialogs.answers = {"Cancel"};
  constexpr engine::Loop kSelection{kBeat / 2, 2 * kBeat};
  files->Export(Part::kSelection, kSelection);
  ASSERT_TRUE(Until([&] { return dialogs.answers.empty(); }));
  EXPECT_EQ(dialogs.asked[0], "Bare can't play and will be skipped. Export anyway?");
  session->Undo();
  session->Undo();
  Export(Part::kSelection, kSelection);
  EXPECT_NEAR(At(Read(wav), 0), 0.25f, 1e-4f);
}

TEST_F(ExportTest, HasNothingOfANoteThatEndsWhereItBegins) {
  Write(kBeat);
  ASSERT_TRUE(Playing());
  AddBareTrack("Bare");
  Write(0);
  constexpr engine::Loop kSelection{kBeat, 2 * kBeat};
  Export(Part::kSelection, kSelection);
  EXPECT_TRUE(dialogs.asked.isEmpty()) << dialogs.asked[0];
  wav.deleteFile();
  // Even one of no length is heard.
  session->Edit("shortening", [](auto& song) {
    song.tracks[1].clips[0].notes = std::vector<engine::Note>{{kBeat, 0, 60, 100}};
  });
  dialogs.answers = {"Cancel"};
  files->Export(Part::kSelection, kSelection);
  ASSERT_TRUE(Until([&] { return dialogs.answers.empty(); }));
  EXPECT_EQ(dialogs.asked[0], "Bare can't play and will be skipped. Export anyway?");
}

TEST_F(ExportTest, MissesNothingOfAKeyThatHasEndedSince) {
  Write(4 * kBeat);
  ASSERT_TRUE(Playing());
  AddBareTrack("Bare");
  Write(0);
  session->Edit("overlapping", [](auto& song) {
    auto& track = song.tracks[1];
    track.clips[0].length = track.places[0].length = 8 * kBeat;
    track.clips[0].notes =
        std::vector<engine::Note>{{0, 8 * kBeat, 60, 100}, {kBeat, kBeat / 2, 60, 100}};
  });
  Export(Part::kSelection, {2 * kBeat, 5 * kBeat});
  EXPECT_TRUE(dialogs.asked.isEmpty()) << dialogs.asked[0];
}

TEST_F(ExportTest, SaysSoWhenNoInstrumentPlaysAnEmptySelection) {
  session->SetInstalled({});
  session->Edit("bare", [](auto& song) { song.tracks[0].instrument = {}; });
  files->Export(Part::kSelection, {0, kBeat});
  ASSERT_TRUE(Until([&] { return !dialogs.asked.isEmpty(); }));
  EXPECT_EQ(dialogs.asked[0], "Nothing to export: nothing audible.");
  dialogs.waiting(0);
}

TEST_F(ExportTest, SaysSoWhenEveryTrackIsMuted) {
  Write(0);
  session->Edit("muting", [](auto& song) { song.tracks[0].mix.mute = true; });
  files->Export(Part::kSong, {});
  ASSERT_TRUE(Until([&] { return !dialogs.asked.isEmpty(); }));
  EXPECT_EQ(dialogs.asked[0], "Nothing to export: everything is muted.");
  dialogs.waiting(0);
}

TEST_F(ExportTest, WritesEachTrackThatMakesASound) {
  Write(0);
  AddTrack();
  AddTrack();
  Write(kBeat);
  ASSERT_TRUE(Playing());
  dialogs.folder = home.getChildFile("Song tracks");
  Export(Part::kEachTrack);
  EXPECT_EQ(dialogs.suggested.getFileName(), "Untitled tracks");
  const auto one = Read(dialogs.folder.getChildFile("1 Faulty.wav"));
  const auto three = Read(dialogs.folder.getChildFile("3 Faulty.wav"));
  EXPECT_NEAR(At(one, 0), 0.25f, 1e-4f);
  EXPECT_EQ(At(three, 0), 0.0f);
  EXPECT_NEAR(At(three, kBeatSamples), 0.25f, 1e-4f);
  EXPECT_EQ(one.getNumSamples(), three.getNumSamples());
  EXPECT_GT(one.getNumSamples(), 4 * kBeatSamples);
  EXPECT_EQ(dialogs.folder.getNumberOfChildFiles(juce::File::findFilesAndDirectories), 2);
}

TEST_F(ExportTest, TheFilesOutsideTheFoldersAddUpToTheMix) {
  Write(0);
  AddTrack();
  Write(kBeat);
  session->SetSend(session->track(), 0, 0.0);  // There is no such bus.
  session->Select(1);
  session->AddBus(Session::Feed::kOut);
  const int group = session->track();
  session->AddEffect(group, effect);
  session->Select(1);
  session->AddBus(Session::Feed::kSend);
  session->Select(1);
  session->SetSend(session->track(), session->song().tracks[3].id, 0.0);
  ASSERT_TRUE(Playing());
  ASSERT_TRUE(Until(
      [&] { return session->playing(project::EffectsOf(session->song(), group)->at(0).id); }));
  Export(Part::kSong);
  const auto song = Read(wav);
  dialogs.folder = home.getChildFile("Song tracks");
  Export(Part::kEachTrack);
  const auto& folder = dialogs.folder;
  const auto level = [&](const char* name, int sample) {
    return At(Read(folder.getChildFile(name)), sample);
  };
  EXPECT_NEAR(level("3 Bus 1/1 Faulty.wav", 1000), 0.25f, 1e-4f);
  EXPECT_NEAR(level("3 Bus 1.wav", 1000), 0.125f, 1e-4f);
  EXPECT_NEAR(level("4 Bus 2.wav", 1000), 0.25f, 1e-4f);
  EXPECT_NEAR(level("2 Faulty.wav", kBeatSamples + 1000), 0.25f, 1e-4f);
  EXPECT_NEAR(At(song, 1000), 0.375f, 1e-4f);
  EXPECT_EQ(folder.getNumberOfChildFiles(juce::File::findFiles), 3);
}

TEST_F(ExportTest, ASidechainHearsAMutedTrack) {
  Write(0);
  session->Edit("muting", [](auto& song) { song.tracks[0].mix.mute = true; });
  AddTrack();
  const int track = session->track();
  Write(0);
  Write(2 * kBeat);
  session->AddEffect(track, effect);
  const int id = project::EffectsOf(session->song(), track)->at(0).id;
  session->SetHears(id, 1);
  ASSERT_TRUE(Playing());
  ASSERT_TRUE(Until([&] { return session->playing(id); }));
  Export(Part::kSong);
  const auto song = Read(wav);
  EXPECT_NEAR(At(song, 1000), 0.0f, 1e-4f);  // As it takes away the same.
  EXPECT_NEAR(At(song, 2 * kBeatSamples + 1000), 0.125f, 1e-4f);
}

TEST_F(ExportTest, NamesTracksSoThatTheyStayInOrder) {
  Write(0);
  for (int i = 1; i < 10; ++i) AddBareTrack("Bare");
  ASSERT_TRUE(Until([&] {
    return session->engine().tracks().begin()->second.state == engine::Engine::State::kPlaying;
  }));
  session->Edit("naming", [](auto& song) { song.tracks[0].instrument->name = "A/B"; });
  ASSERT_TRUE(Until([&] {
    return session->song().tracks[0].instrument->name == "A/B" &&
           session->engine().tracks().begin()->second.state == engine::Engine::State::kPlaying;
  }));
  const auto order = Place(*session, Part::kEachTrack, home);
  ASSERT_EQ(order.job.outputs.size(), 1u);
  EXPECT_EQ(order.job.outputs[0].file.getFullPathName(),
            home.getChildFile("01 AB.wav").getFullPathName());
}

TEST_F(ExportTest, HasTheTempoOfTheSong) {
  session->Edit("slowing", [](auto& song) {
    song.tempo = {{0, 60}};
    song.meters = {{0, 3, 4}};
  });
  Write(kBeat);
  ASSERT_TRUE(Playing());
  Export(Part::kSong);
  const auto audio = Read(wav);
  EXPECT_EQ(At(audio, 2 * kBeatSamples - kBlock), 0.0f);
  EXPECT_NEAR(At(audio, 2 * kBeatSamples), 0.25f, 1e-4f);
  EXPECT_EQ(Place(*session, Part::kSong, wav).job.timeline.meters, session->song().meters);
}

TEST_F(ExportTest, HasTheRateOfTheOutput) {
  setenv("RATE", "44100", 1);
  Open();
  unsetenv("RATE");
  Write(0);
  ASSERT_TRUE(Playing());
  Export(Part::kSong);
  juce::WavAudioFormat format;
  const std::unique_ptr<juce::AudioFormatReader> reader(
      format.createReaderFor(wav.createInputStream().release(), true));
  ASSERT_NE(reader, nullptr);
  EXPECT_EQ(reader->sampleRate, 44100);
}

TEST_F(ExportTest, ThereIsNothingOfAnEmptySong) {
  for (const auto part : {Part::kSong, Part::kLoop, Part::kSelection, Part::kEachTrack}) {
    EXPECT_FALSE(Has(session->song(), part));
    files->Export(part);
  }
  Write(0);
  EXPECT_TRUE(Has(session->song(), Part::kSong));
  EXPECT_TRUE(Has(session->song(), Part::kEachTrack));
}

TEST_F(ExportTest, AsksBeforeItReplacesAnything) {
  Write(0);
  ASSERT_TRUE(Playing());
  ASSERT_TRUE(wav.replaceWithText("The last one"));
  dialogs.answers = {"Cancel"};
  files->Export(Part::kSong);
  EXPECT_EQ(dialogs.asked[0], "Song.wav already exists. Replace it?");
  EXPECT_EQ(wav.loadFileAsString(), "The last one");
  dialogs.answers = {"Replace"};
  Export(Part::kSong);
  EXPECT_NEAR(At(Read(wav), 0), 0.25f, 1e-4f);

  dialogs.folder = home.getChildFile("Song");
  dialogs.answers = {"Cancel"};
  files->Export(Part::kSong);
  EXPECT_EQ(dialogs.asked[2], "Song.wav already exists. Replace it?");

  const auto folder = home.getChildFile("Tracks");
  ASSERT_TRUE(folder.getChildFile("Notes.txt").create().wasOk());
  dialogs.folder = folder;
  dialogs.answers = {"Replace"};
  Export(Part::kEachTrack);
  EXPECT_EQ(dialogs.asked[3],
            "Tracks already exists. Replace its tracks? Files for muted or silent tracks will be "
            "deleted. Other files are kept.");
  EXPECT_TRUE(folder.getChildFile("1 Faulty.wav").existsAsFile());
  EXPECT_TRUE(folder.getChildFile("Notes.txt").existsAsFile());
}

TEST_F(ExportTest, SaysWhichTracksWouldBeMissing) {
  Write(0);
  ASSERT_TRUE(Playing());
  AddTrack();
  ASSERT_TRUE(Playing());
  Write(0);
  session->Play(juce::MidiMessage::noteOn(1, faults::kAborts, juce::uint8{100}));
  ASSERT_TRUE(Until([&] { return session->off(); }));
  AddBareTrack("Empty");
  session->Select(1);
  ASSERT_TRUE(Playing());
  dialogs.answers = {"Cancel"};
  files->Export(Part::kSong);
  ASSERT_TRUE(Until([&] { return dialogs.answers.empty(); }));
  EXPECT_EQ(dialogs.asked[0], "Track 2 can't play and will be skipped. Export anyway?");
  EXPECT_FALSE(wav.exists());
  dialogs.answers = {"Export"};
  Export(Part::kSong);
  EXPECT_NEAR(At(Read(wav), 0), 0.25f, 1e-4f);
}

TEST_F(ExportTest, SaysWhenNothingPlays) {
  Write(0);
  ASSERT_TRUE(Playing());
  session->Play(juce::MidiMessage::noteOn(1, faults::kAborts, juce::uint8{100}));
  ASSERT_TRUE(Until([&] { return session->off(); }));
  for (const auto part : {Part::kSong, Part::kEachTrack}) {
    dialogs.asked.clear();
    dialogs.answers = {"OK"};
    files->Export(part);
    ASSERT_TRUE(Until([&] { return dialogs.answers.empty(); }));
    EXPECT_EQ(dialogs.asked[0], "Nothing to export: Track 1 can't play.");
  }
  EXPECT_FALSE(wav.exists());
}

TEST_F(ExportTest, HasTheEffectsAsTheyAre) {
  Write(0);
  session->AddEffect(1, effect);
  session->AddEffect(engine::kMix, effect);
  ASSERT_TRUE(Playing());
  ASSERT_TRUE(Until([&] { return session->Status().isEmpty(); }));
  Export(Part::kSong);
  EXPECT_NEAR(At(Read(wav), 0), 0.0625f, 1e-4f);
  dialogs.folder = home.getChildFile("Tracks");
  Export(Part::kEachTrack);
  EXPECT_NEAR(At(Read(dialogs.folder.getChildFile("1 Faulty.wav")), 0), 0.125f, 1e-4f);
  EXPECT_TRUE(dialogs.asked.isEmpty());
}

TEST_F(ExportTest, SaysWhichEffectsAreNotHere) {
  session->SetInstalled({faulty});
  Write(0);
  session->AddEffect(1, effect);
  ASSERT_TRUE(Playing());
  dialogs.answers = {"Export"};
  Export(Part::kSong);
  EXPECT_EQ(dialogs.asked[0],
            effect.name + " can't be loaded and will be bypassed. Export anyway?");
  EXPECT_NEAR(At(Read(wav), 0), 0.25f, 1e-4f);
}

// What a bounce has to leave as it was. On the track are a volume, a pan that moves, an effect that
// takes time and what it sends, at a tempo at which beats aren't whole samples.
class BounceTest : public ExportTest {
 protected:
  void Song() {
    Write(kBeat);
    Write(5 * kBeat);
    bass = session->track();
    auto late = project::Describe(effect);  // By 2,400 samples.
    juce::MemoryBlock settings;
    juce::MemoryOutputStream(settings, false).writeFloat(0.5f);
    juce::MemoryOutputStream(settings, true).writeFloat(0.1f);
    late.settings = settings;
    session->Edit("an effect", [&, id = session->NewId()](auto& song) {
      project::Find(song, bass)->effects.push_back({.id = id, .plugin = late});
    });
    session->AddBus(Session::Feed::kSend);
    session->AddEffect(session->track(), effect);
    session->Select(bass);
    session->Edit("a mix", [&](auto& song) {
      song.tempo = {{0, 137.0}};
      auto& track = *project::Find(song, bass);
      track.mix.volume = -3.0;
      track.curves.pan = {{0, 0.5f}, {6 * kBeat, 1.0f}};
    });
    ASSERT_TRUE(
        Until([&] { return session->Status().isEmpty() && session->engine().devices().rate > 0; }));
  }
  juce::AudioBuffer<float> Mix() {
    wav.deleteFile();
    Export(Part::kSong);
    return Read(wav);
  }
  void Bounce(const studio::Bounce& what) {
    const int before = dialogs.exports;
    files->Bounce(what);
    ASSERT_TRUE(Until([&] { return dialogs.exports > before; }));
    ASSERT_TRUE(Until([&] { return dialogs.progress == nullptr && !session->waits(); }));
  }
  // Sample by sample, and whatever is left of the longer one is silent.
  static void ExpectSame(const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b) {
    ASSERT_GT(a.getNumSamples(), 0);
    ASSERT_GT(a.getMagnitude(0, a.getNumSamples()), 0.01f);
    const int most = std::max(a.getNumSamples(), b.getNumSamples());
    for (int c = 0; c < 2; ++c)
      for (int i = 0; i < most; ++i) {
        const auto at = [&](const auto& audio) {
          return i < audio.getNumSamples() ? audio.getSample(c, i) : 0.0f;
        };
        ASSERT_NEAR(at(a), at(b), 1e-5f) << c << " at " << i;
      }
  }
  const project::Track& Track(int id) const { return *project::Find(session->song(), id); }

  int bass = 0;
};

TEST_F(BounceTest, InPlaceLeavesTheMixTheSame) {
  Song();
  const auto before = Mix();
  const auto was = Track(bass);
  Bounce({.track = bass, .in_place = true});
  EXPECT_EQ(dialogs.exporting, "Bouncing " + was.name);
  const auto& now = Track(bass);
  EXPECT_TRUE(now.audio && !now.instrument && now.effects.empty());
  EXPECT_EQ(now.name, was.name);
  EXPECT_EQ(now.mix, was.mix);
  EXPECT_EQ(now.sends, was.sends);
  ASSERT_EQ(now.places.size(), 1u);
  EXPECT_EQ(now.places[0].start, 0);
  EXPECT_EQ(session->song().tracks.size(), 2u);
  EXPECT_EQ(session->undoes(), "Bounce " + was.name);
  ExpectSame(before, Mix());
  session->Undo();
  ASSERT_TRUE(Until([&] { return session->Status().isEmpty() && session->playing(bass); }));
  EXPECT_EQ(Track(bass), was);
  ExpectSame(before, Mix());
}

TEST_F(BounceTest, ToANewTrackLeavesTheMixTheSameAndTheOldOneMuted) {
  Song();
  session->Solo(bass, true);
  const auto before = Mix();
  const auto was = Track(bass);
  Bounce({.track = bass});
  ASSERT_EQ(session->song().tracks.size(), 3u);
  const auto& added = session->song().tracks[1];  // Right after it.
  EXPECT_TRUE(added.audio);
  EXPECT_EQ(added.name, was.name + " Bounce");
  EXPECT_EQ(added.sends, was.sends);
  EXPECT_EQ(session->track(), added.id);
  EXPECT_TRUE(session->soloed(added.id));
  EXPECT_TRUE(Track(bass).mix.mute);
  EXPECT_EQ(Track(bass).places, was.places);
  ExpectSame(before, Mix());
  session->Undo();
  EXPECT_EQ(Track(bass), was);
}

TEST_F(BounceTest, AClipGoesToANewTrackWithoutTheOthers) {
  Song();
  const auto before = Mix();
  const auto second = Track(bass).places[1];
  Bounce({.track = bass, .clip = second});
  ASSERT_EQ(session->song().tracks.size(), 3u);
  const auto& added = session->song().tracks[1];
  ASSERT_EQ(added.places.size(), 1u);
  EXPECT_EQ(added.places[0].start, 5 * kBeat);
  EXPECT_EQ(Track(bass).places.size(), 1u);
  EXPECT_EQ(Track(bass).clips.size(), 1u);
  EXPECT_FALSE(Track(bass).mix.mute);
  EXPECT_EQ(session->undoes(), "Bounce Clip");
  const auto after = Mix();
  for (const double beat : {1.5, 5.5, 5.9})
    EXPECT_NEAR(At(before, juce::roundToInt(beat * 48000 * 60 / 137)),
                At(after, juce::roundToInt(beat * 48000 * 60 / 137)), 1e-4f)
        << beat;
}

// A mute is of the mix, which the track keeps.
TEST_F(BounceTest, ATrackThatIsMutedStaysThatWay) {
  Song();
  session->Edit("mute", [&](auto& song) { project::Find(song, bass)->mix.mute = true; });
  Bounce({.track = bass, .in_place = true});
  EXPECT_TRUE(Track(bass).audio && Track(bass).mix.mute);
  session->Edit("unmute", [&](auto& song) { project::Find(song, bass)->mix.mute = false; });
  EXPECT_GT(Mix().getMagnitude(0, 48000), 0.01f);
}

// And is as sharp as it was where it begins, which is between two samples.
TEST_F(BounceTest, AnAudioTrackTakesItsEffectsIn) {
  Song();
  const auto sound = home.getChildFile("Rise.wav");
  faults::WriteSound(sound, faults::Ramp(3000, 0.1f, 2e-4f), 48000);
  session->AddSounds({sound}, 0, 3 * kBeat);
  const int rise = session->track();
  session->AddEffect(rise, effect);
  ASSERT_TRUE(Until([&] { return session->playing(Track(rise).effects[0].id); }));
  const auto before = Mix();
  Bounce({.track = rise, .in_place = true});
  EXPECT_TRUE(Track(rise).effects.empty());
  ExpectSame(before, Mix());
}

TEST_F(BounceTest, IsHeardAgainAfterUndoAndRedo) {
  Song();
  Bounce({.track = bass, .in_place = true});
  session->Undo();
  ASSERT_TRUE(Until([&] { return session->playing(bass) && !session->waits(); }));
  session->Redo();
  ASSERT_TRUE(Until([&] { return !session->waits() && Track(bass).audio; }));
  session->Edit("only that", [&](auto& song) {
    for (auto& track : song.tracks) track.sends.clear();
    song.loop = engine::Loop{kBeat, 2 * kBeat};
  });
  session->engine().PlaySong(static_cast<double>(kBeat));
  EXPECT_TRUE(Until([&] { return session->engine().TakePeak() > 0.02f; }));
}

TEST_F(BounceTest, CancelLeavesNothingBehind) {
  Song();
  const auto was = session->undoes();
  files->Bounce({.track = bass, .in_place = true});
  ASSERT_TRUE(Until([&] { return dialogs.progress != nullptr; }));
  dialogs.cancel();
  EXPECT_EQ(session->undoes(), was);
  EXPECT_FALSE(Track(bass).audio);
  EXPECT_FALSE(project::SoundFile(session->place(), "x").getParentDirectory().exists());
  Bounce({.track = bass, .in_place = true});  // It isn't busy any more.
  EXPECT_TRUE(Track(bass).audio);
}

// Plug-ins are asked for their settings first, and the song can change until they answer.
TEST_F(BounceTest, AClipThatGoesMeanwhileIsNotBounced) {
  Song();
  const auto second = Track(bass).places[1];
  files->Bounce({.track = bass, .clip = second});
  session->Edit("delete",
                [&](auto& song) { project::RemovePlace(*project::Find(song, bass), second); });
  bool answered = false;
  session->Fetch([&] { answered = true; });
  ASSERT_TRUE(Until([&] { return answered; }));
  Bounce({.track = bass, .in_place = true});  // It isn't busy any more.
  EXPECT_EQ(dialogs.exports, 1);
  EXPECT_EQ(session->song().tracks.size(), 2u);
  EXPECT_TRUE(Track(bass).audio);
}

TEST_F(BounceTest, HasTheLastNotesOfARecording) {
  Song();
  const auto places = Track(bass).places.size();
  session->on_end_take = [&] { Write(0); };
  Bounce({.track = bass});
  EXPECT_EQ(Track(bass).places.size(), places + 1);
  EXPECT_EQ(session->undoes(), "Bounce " + Track(bass).name);  // So that came before it.
}

TEST_F(BounceTest, MakesTheSongLongerByItsRingOnly) {
  Song();
  const auto end = [&] { return project::EndOf(session->song()); };
  const auto was = end();
  Bounce({.track = bass, .in_place = true});
  const auto rung = end();
  EXPECT_GE(rung, was);
  EXPECT_LT(rung, was + kBeat);
  Bounce({.track = bass, .in_place = true});
  EXPECT_EQ(end(), rung);
}

// Three beats of sound, from a clip of two, and one of silence.
TEST_F(BounceTest, EndsOnceItHasRungOut) {
  ASSERT_TRUE(Playing());
  Write(0);
  Write(8 * kBeat);
  auto audio = faults::Ramp(4 * kBeatSamples, 0.1f, 0.0f);
  audio.clear(3 * kBeatSamples, kBeatSamples);
  const auto file = project::SoundFile(session->place(), "Rings.wav");
  ASSERT_TRUE(file.getParentDirectory().createDirectory().wasOk());
  faults::WriteSound(file, audio, 48000);
  ASSERT_EQ(Track(1).places[0].length, 2 * kBeat);
  session->SetBounced({.track = 1, .clip = Track(1).places[0]}, "Rings.wav");
  EXPECT_EQ(session->song().tracks[1].places[0].length, 3 * kBeat);
  session->Undo();
  session->Edit("one clip", [](auto& song) { song.tracks[0].places.resize(1); });
  session->SetBounced({.track = 1, .in_place = true}, "Rings.wav");
  ASSERT_TRUE(Until([&] { return !session->waits(); }));
  EXPECT_EQ(Track(1).places[0].length, 3 * kBeat);
}

TEST_F(BounceTest, LeavesTheEndOfASongThatGoesOn) {
  Song();
  session->AddTrack();
  Write(20 * kBeat);
  const auto was = project::EndOf(session->song());
  Bounce({.track = bass});
  EXPECT_EQ(Track(session->track()).places[0].length, was);
  EXPECT_EQ(project::EndOf(session->song()), was);
}

// Known before it is rendered, which would take long and leave a file of many gigabytes.
TEST_F(BounceTest, IsNotLongerThanASoundCanBe) {
  ASSERT_TRUE(Playing());
  Write(3 * 24 * 60 * 60 * kBeat);
  dialogs.answers = {"OK"};
  files->Bounce({.track = 1});
  ASSERT_TRUE(Until([&] { return dialogs.answers.empty() || dialogs.progress != nullptr; }));
  ASSERT_EQ(dialogs.asked.size(), 1);
  EXPECT_EQ(dialogs.asked[0],
            "Nothing to bounce: " + Track(1).name + " would be longer than a day.");
  Bounce({.track = 1, .clip = Track(1).places[0]});  // Which is short.
  EXPECT_EQ(session->song().tracks.size(), 2u);
}

TEST_F(BounceTest, KeepsWhatIsLouderThanFullScale) {
  ASSERT_TRUE(Playing());
  const auto sound = home.getChildFile("Loud.wav");
  faults::WriteSound(sound, faults::Ramp(3000, 1.5f, 0.0f), 48000);
  session->AddSounds({sound}, 0, 0);
  const int loud = session->track();
  Bounce({.track = loud, .in_place = true});
  EXPECT_TRUE(dialogs.asked.isEmpty());
  EXPECT_NEAR(At(Read(project::SoundFile(session->place(), Track(loud).clips[0].audio->file)), 100),
              1.5f, 1e-5f);
}

TEST_F(BounceTest, AClipCutFromTheMiddleOfItsFileHasThatPart) {
  ASSERT_TRUE(Playing());
  const auto sound = home.getChildFile("Rise.wav");
  faults::WriteSound(sound, faults::Ramp(48000, 0.1f, 1e-5f), 48000);
  session->AddSounds({sound}, 0, 0);
  const int rise = session->track();
  session->Edit("cut", [&](auto& song) {
    auto& track = *project::Find(song, rise);
    track.places[0] = project::From(track.clips[0], track.places[0], kBeat, engine::TempoMap({}));
  });
  Bounce({.track = rise, .clip = Track(rise).places[0]});
  const auto& added = session->song().tracks.back();
  EXPECT_EQ(added.places[0].start, kBeat);
  EXPECT_TRUE(Track(rise).places.empty());
  const auto audio = Read(project::SoundFile(session->place(), added.clips[0].audio->file));
  EXPECT_NEAR(At(audio, 10000), 0.1f + 1e-5f * (kBeatSamples + 10000), 1e-5f);
}

TEST_F(BounceTest, WhatIsSilentIsNotBounced) {
  Song();
  session->Edit("no notes", [&](auto& song) {
    for (auto& clip : project::Find(song, bass)->clips) clip.notes = std::vector<engine::Note>();
  });
  dialogs.answers = {"OK"};
  Bounce({.track = bass, .in_place = true});
  EXPECT_EQ(dialogs.asked[0], "Bounce failed: Nothing audible");
  EXPECT_FALSE(Track(bass).audio);
}

TEST_F(BounceTest, SaysWhyItCannot) {
  Song();
  dialogs.answers = {"OK"};
  session->AddTrack();
  const int mod = session->track();
  session->SetInstrument(faulty);
  session->SetMover(true);
  session->Follow(bass, true);
  Write(0);  // Notes, but it isn't heard.
  files->Bounce({.track = bass, .in_place = true});
  EXPECT_EQ(dialogs.asked[0], Track(mod).name + " follows the notes of " + Track(bass).name +
                                  ". Bounce to a new track instead.");
  EXPECT_FALSE(session->CanBounce(mod));
  session->Select(bass);
  ASSERT_TRUE(Until([&] { return session->playing(bass); }));
  session->Play(juce::MidiMessage::noteOn(1, faults::kAborts, juce::uint8{100}));
  ASSERT_TRUE(Until([&] { return session->off(); }));
  // All is muted now, but that isn't why.
  session->Edit("mute", [&](auto& song) { project::Find(song, bass)->mix.mute = true; });
  dialogs.answers = {"OK"};
  files->Bounce({.track = bass});
  ASSERT_TRUE(Until([&] { return dialogs.answers.empty(); }));
  EXPECT_EQ(dialogs.asked[1], "Nothing to bounce: " + Track(bass).name + " can't play.");
}

TEST_F(BounceTest, AsksAboutAnEffectThatIsNotHere) {
  session->SetInstalled({faulty});
  Write(0);
  session->AddEffect(1, effect);
  ASSERT_TRUE(Playing());
  dialogs.answers = {"Cancel"};
  files->Bounce({.track = 1, .in_place = true});
  ASSERT_TRUE(Until([&] { return dialogs.answers.empty(); }));
  EXPECT_EQ(dialogs.asked[0],
            effect.name + " can't be loaded and will be bypassed. Bounce anyway?");
  EXPECT_FALSE(Track(1).audio);
}

// Whether it crashed or hung.
class OffTest : public ExportTest, public ::testing::WithParamInterface<float> {};

TEST_P(OffTest, HasNothingWhileAnEffectOnTheMixIsOff) {
  Write(0);
  session->Edit("louder", [](auto& song) { song.tracks[0].mix.volume = 6.0; });
  ASSERT_TRUE(Playing());
  // Until it is as loud as the effect can't stand.
  for (int i = 0; i < 3; ++i)
    session->Play(juce::MidiMessage::noteOn(1, faults::kTurnsUp, juce::uint8{100}));
  juce::VST3PluginFormatHeadless format;
  juce::String error;
  const auto made = format.createInstanceFromDescription(effect, 48000, 480, error);
  ASSERT_NE(made, nullptr) << error;
  made->getParameters()[0]->setValue(GetParam());
  juce::AudioBuffer<float> audio(2, 480);
  juce::MidiBuffer midi;
  made->prepareToPlay(48000, 480);
  made->processBlock(audio, midi);
  juce::MemoryBlock settings;
  made->getStateInformation(settings);
  session->Edit("an effect", [&](auto& song) {
    song.effects.push_back({50, project::Describe(effect)});
    song.effects[0].plugin.settings = settings;
  });
  ASSERT_TRUE(Until([&] { return session->playing(50); }));
  session->Play(juce::MidiMessage::noteOn(1, 60, juce::uint8{100}));
  ASSERT_TRUE(Until([&] { return session->off(); }));
  ASSERT_TRUE(Playing());
  dialogs.answers = {"OK"};
  files->Export(Part::kSong);
  ASSERT_TRUE(Until([&] { return dialogs.answers.empty(); }));
  EXPECT_EQ(dialogs.asked[0], "Nothing to export: " + effect.name + " on Main isn't running.");
}

INSTANTIATE_TEST_SUITE_P(Each, OffTest, ::testing::Values(0.5f, faults::kHangingLevel));

TEST_F(ExportTest, WaitsForAPluginThatMayYetBeFound) {
  Write(0);
  session->AddEffect(1, effect);
  const auto song = home.getChildFile("Scanned.mqstudio");
  bool saved = false;
  session->Save(song, [&](const juce::Result& how) { saved = how.wasOk(); });
  ASSERT_TRUE(Until([&] { return saved; }));
  files.reset();
  session =
      std::make_unique<Session>(Runfile("SILENT_ENGINE"), home.getChildFile("Untitled.mqstudio"));
  files = std::make_unique<Files>(*session, dialogs);
  ASSERT_TRUE(session->Open(song).wasOk());
  session->SetInstalled({faulty}, true);
  ASSERT_TRUE(Until([&] {
    const auto& tracks = session->engine().tracks();
    return !tracks.empty() && tracks.begin()->second.state == engine::Engine::State::kPlaying;
  }));
  dialogs.answers = {"OK"};
  files->Export(Part::kSong);
  ASSERT_TRUE(Until([&] { return !dialogs.asked.isEmpty(); }));
  EXPECT_EQ(dialogs.asked[0], "Still loading: " + effect.name + ". Try again in a moment.");
}

TEST_F(ExportTest, SaysWhenAnInstrumentIsStillLoading) {
  Write(0);
  dialogs.answers = {"OK"};
  files->Export(Part::kSong);
  ASSERT_TRUE(Until([&] { return dialogs.answers.empty(); }));
  EXPECT_EQ(dialogs.asked[0], "Still loading: Track 1. Try again in a moment.");
  ASSERT_TRUE(Playing());
  Export(Part::kSong);
  EXPECT_TRUE(wav.exists());
}

// One that is there already would open, and the tracks would go inside it.
TEST_F(ExportTest, SuggestsAFolderThatIsNotThere) {
  Write(0);
  ASSERT_TRUE(Playing());
  dialogs.folder = home.getChildFile("Untitled tracks");
  Export(Part::kEachTrack);
  EXPECT_EQ(dialogs.suggested.getFileName(), "Untitled tracks");
  dialogs.folder = juce::File();
  files->Export(Part::kEachTrack);
  EXPECT_EQ(dialogs.suggested, home.getChildFile("Untitled tracks(2)"));
}

TEST_F(ExportTest, TheNextGoesWhereTheLastOneDid) {
  Write(0);
  ASSERT_TRUE(Playing());
  dialogs.folder = home.getChildFile("Mixes/One.wav");
  Export(Part::kSong);
  EXPECT_TRUE(dialogs.folder.existsAsFile());
  dialogs.folder = juce::File();
  files->Export(Part::kSong);
  EXPECT_EQ(dialogs.suggested, home.getChildFile("Mixes/Untitled.wav"));
  EXPECT_NE(session->place().getParentDirectory(), dialogs.suggested.getParentDirectory());
}

TEST_F(ExportTest, SaysWhenItIsTooLoud) {
  for (int i = 0; i < 6; ++i) {
    if (i > 0) AddTrack();
    Write(0);
  }
  ASSERT_TRUE(Playing());
  dialogs.answers = {"OK"};
  Export(Part::kSong);
  ASSERT_EQ(dialogs.asked.size(), 1);
  EXPECT_EQ(dialogs.asked[0],
            "Exported, but the peak is 3.5 dB over full scale and will clip. Lower the "
            "volume and export again.");
  EXPECT_NEAR(At(Read(wav), 0), 1.5f, 1e-4f);
}

TEST_F(ExportTest, CanBeCancelledAndDoneAgain) {
  Write(0, faults::kFallsBehind);
  Write(400 * kBeat);
  ASSERT_TRUE(Playing());
  files->Export(Part::kSong);
  ASSERT_TRUE(Until([&] { return dialogs.progress != nullptr && *dialogs.progress > 0; }));
  files->Export(Part::kSong);  // Which does nothing meanwhile.
  dialogs.cancel();
  EXPECT_EQ(dialogs.progress, nullptr);
  EXPECT_FALSE(wav.exists());
  EXPECT_EQ(home.findChildFiles(juce::File::findFiles, false, "*.wav").size(), 0);
  session->Undo();
  session->Undo();
  Write(0);
  Export(Part::kSong);
  EXPECT_TRUE(wav.exists());
  EXPECT_TRUE(dialogs.asked.isEmpty());
}

TEST_F(ExportTest, APluginThatCrashesThereLeavesTheSongPlaying) {
  Write(0);
  Write(4 * kBeat, faults::kAborts);
  ASSERT_TRUE(Playing());
  dialogs.answers = {"OK"};
  Export(Part::kSong);
  EXPECT_EQ(dialogs.asked[0], "Export failed: Faulty crashed");
  EXPECT_FALSE(wav.exists());
  EXPECT_TRUE(session->playing());
}

// Cut, and then going round, from the song's own copy.
TEST_F(ExportTest, AudioTracksAreInIt) {
  const auto file = home.getChildFile("Hit.wav");
  engine::testing::WriteSound(file, engine::testing::Ramp(48000, 0.25f, 0.0f, 1), 48000);
  session->DeleteTrack();
  session->AddSounds({file}, 0, 2 * kBeat);  // A second in, and as long.
  file.deleteFile();
  session->Edit("looping", [](auto& song) {
    song.tracks[0].places[0].length = 6 * kBeat;
    song.tracks[0].places[0].repeats = true;
  });
  Export(Part::kSong);
  const auto audio = Read(wav);
  EXPECT_EQ(At(audio, 40000), 0.0f);
  for (const int sample : {50000, 100000, 180000})
    EXPECT_NEAR(At(audio, sample), 0.25f, 0.001f) << sample;
}

TEST_F(ExportTest, AsksBeforeItLeavesOutAFileThatHasGone) {
  const auto write = [&](const char* name, float level) {
    const auto file = home.getChildFile(name);
    engine::testing::WriteSound(file, engine::testing::Ramp(48000, level, 0.0f, 1), 48000);
    return file;
  };
  session->DeleteTrack();
  session->AddSounds({write("Here.wav", 0.25f)}, 0, 0);
  session->AddSounds({write("Gone.wav", 0.5f)}, 0, 4 * kBeat);
  const auto gone =
      project::SoundFile(session->place(), session->song().tracks[1].clips[0].audio->file);
  ASSERT_TRUE(gone.deleteFile());
  // Where it isn't heard, it isn't missed.
  Export(Part::kSelection, {0, 2 * kBeat});
  EXPECT_TRUE(dialogs.asked.isEmpty());
  ASSERT_TRUE(wav.deleteFile());
  dialogs.answers = {"Export"};
  Export(Part::kSong);
  ASSERT_EQ(dialogs.asked.size(), 1);
  EXPECT_EQ(dialogs.asked[0],
            "Can't read " + gone.getFileName() + ", which will be skipped. Export anyway?");
  EXPECT_NEAR(At(Read(wav), 24000), 0.25f, 0.001f);
}

}  // namespace
}  // namespace studio
