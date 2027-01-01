#include "domains/media/apps/studio/session.h"

#include <gtest/gtest.h>
#include <sys/stat.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <future>
#include <memory>
#include <thread>
#include <utility>
#include <vector>

#include "domains/media/apps/studio/answers.h"
#include "domains/media/apps/studio/commands.h"
#include "domains/media/apps/studio/target.h"
#include "domains/media/libs/engine/testing/faults.h"
#include "domains/media/libs/engine/testing/screen.h"
#undef Status  // X's, and not ours.

namespace studio {
namespace {

using engine::testing::Fault;

juce::File Runfile(const char* variable) {
  return juce::File::getCurrentWorkingDirectory().getChildFile(std::getenv(variable));
}

// An edit that is another each time.
void Exclaim(project::Project& song) { song.tracks[0].name += "!"; }

class SessionTest : public ::testing::Test {
 protected:
  // The first plug-in of a track that has any.
  std::optional<int> Trouble(int track) const {
    if (session->TroubleWith(track).isNotEmpty()) return track;
    for (const auto& effect : project::Find(session->song(), track)->effects)
      if (effect.on && session->TroubleWith(effect.id).isNotEmpty()) return effect.id;
    return {};
  }
  void SetUp() override {
    setenv("KEYBOARD", "/dev/null", 1);
    home.deleteRecursively();
    faulty = Describe("FAULTY");
    example = Describe("EXAMPLE");
    effect = Describe("FAULTY_EFFECT");
    session = Start();
  }
  void TearDown() override {
    session.reset();
    home.deleteRecursively();
  }

  static juce::PluginDescription Describe(const char* variable) {
    juce::VST3PluginFormatHeadless format;
    juce::OwnedArray<juce::PluginDescription> found;
    format.findAllTypesForFile(found, Runfile(variable).getFullPathName());
    EXPECT_EQ(found.size(), 1);
    return *found[0];
  }
  std::unique_ptr<Session> Start(const juce::File& program = Runfile("SILENT_ENGINE")) const {
    return std::make_unique<Session>(program, untitled);
  }

  [[nodiscard]] bool Until(const std::function<bool()>& so, int seconds = 30) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    while (std::chrono::steady_clock::now() < end) {
      if (so()) return true;
      session->engine().Tick();
      std::this_thread::sleep_for(std::chrono::milliseconds(engine::Engine::kTickMs));
    }
    return false;
  }
  [[nodiscard]] bool Playing() {
    return Until([&] { return session->playing(); });
  }
  void Press(int note) { session->Play(juce::MidiMessage::noteOn(1, note, juce::uint8{100})); }
  juce::Result Save(const juce::File& folder) {
    std::optional<juce::Result> result;
    session->Save(folder, [&](const juce::Result& how) { result = how; });
    EXPECT_TRUE(Until([&] { return result.has_value(); }));
    return result.value_or(juce::Result::fail("It never said"));
  }
  void Keep() {
    session->Autosave();
    session->Settle();
  }
  juce::MemoryBlock Settings() const {
    const auto& instrument = session->song().tracks.at(0).instrument;
    return instrument ? *instrument->settings : juce::MemoryBlock();
  }
  // A new song that plays the faulty one, with its first settings heard.
  void Begin() {
    session->SetInstalled({faulty, example});
    session->SetInstrument(faulty);
    ASSERT_TRUE(Playing());
    ASSERT_TRUE(Until([&] { return !Settings().isEmpty(); }));
  }
  // In place of one that plays, which hands over its settings first.
  void Switch(const juce::PluginDescription& plugin) {
    session->SetInstrument(plugin);
    ASSERT_TRUE(Until([&] { return session->instrument()->name == plugin.name; }));
  }
  [[nodiscard]] bool Sounds() {
    return Until([&] { return session->engine().TakePeak() > 0.0f; }, 10);
  }
  [[nodiscard]] bool FallsSilent() {
    EXPECT_FALSE(Until([] { return false; }, 1));
    session->engine().TakePeak();
    return !Until([&] { return session->engine().TakePeak() > 0.0f; }, 1);
  }
  void Hold() { Press(60); }
  // With all that it was told so far.
  void CatchUp() {
    bool caught_up = false;
    session->Fetch([&] { caught_up = true; });
    ASSERT_TRUE(Until([&] { return caught_up; }));
  }
  // The loudest sample there is now, whatever sounded before.
  [[nodiscard]] bool Hears(float level) {
    return Until([&] { return std::abs(session->engine().TakePeak() - level) < 1e-5f; }, 10);
  }
  // A second track that plays the faulty one.
  void AddATrack() {
    session->Edit("Add Track", [&](auto& song) {
      song.tracks.push_back({"Track 2", project::Describe(faulty), 2});
    });
    ASSERT_TRUE(Until([&] {
      const auto& track = session->engine().tracks().at(2);
      return track.state == engine::Engine::State::kPlaying && !track.settings.isEmpty();
    }));
  }
  // Either of the faulty ones, this loud.
  static juce::MemoryBlock Saved(const juce::PluginDescription& of, float level) {
    juce::VST3PluginFormatHeadless format;
    juce::String error;
    const auto made = format.createInstanceFromDescription(of, 48000, 480, error);
    EXPECT_NE(made, nullptr) << error;
    made->getParameters()[0]->setValue(level);
    juce::AudioBuffer<float> audio(2, 480);
    juce::MidiBuffer midi;
    made->prepareToPlay(48000, 480);
    made->processBlock(audio, midi);
    juce::MemoryBlock settings;
    made->getStateInformation(settings);
    return settings;
  }
  // As Begin, with a key held, but as loud as an effect here can't stand.
  void BeginLoud() { BeginAt(0.95f); }
  void BeginAt(float level) {
    session->SetInstalled({faulty, example, effect});
    session->Edit("a loud one", [&](auto& song) {
      song.tracks[0].instrument = project::Describe(faulty);
      song.tracks[0].instrument->settings = Saved(faulty, level);
      song.tracks[0].id = 5;
    });
    ASSERT_TRUE(Playing());
    Hold();
    ASSERT_TRUE(Hears(level));
  }
  [[nodiscard]] bool Loaded(int plugin) {
    return Until([&] {
      const auto& all = session->engine().tracks();
      return all.contains(plugin) && all.at(plugin).state == engine::Engine::State::kPlaying &&
             !all.at(plugin).settings.isEmpty();
    });
  }
  // On this track, in the order that it goes through them.
  std::vector<int> Chain(int track) const {
    std::vector<int> ids;
    for (const auto& each : *project::EffectsOf(session->song(), track)) ids.push_back(each.id);
    return ids;
  }
  static void DeleteTheFirst(project::Project& song) { song.tracks.erase(song.tracks.begin()); }
  void Wait(double seconds) { std::this_thread::sleep_for(std::chrono::duration<double>(seconds)); }
  // The player turns a knob.
  // Long enough that the next turn is another.
  void Pause() {
    EXPECT_FALSE(Until([] { return false; }, 1));
  }
  // Once whatever it is of has said how it sounds.
  void Undo() {
    session->Undo();
    ASSERT_TRUE(Until([&] { return !session->waits(); }));
  }
  void Redo() {
    session->Redo();
    ASSERT_TRUE(Until([&] { return !session->waits(); }));
  }
  void Turn(Fault how = Fault::kTurnsUp) {
    const auto before = Settings();
    Press(how);
    ASSERT_TRUE(Until([&] { return Settings() != before; }));
  }

  const juce::ScopedJuceInitialiser_GUI juce_;
  const juce::File home = juce::File(::testing::TempDir()).getChildFile("home");
  const juce::File untitled = home.getChildFile("Untitled.mqstudio");
  const juce::File song = home.getChildFile("Song.mqstudio");
  juce::PluginDescription faulty, example, effect;
  std::unique_ptr<Session> session;
};

TEST_F(SessionTest, ATrackHasNoInstrumentUntilThePlayerChooses) {
  EXPECT_EQ(session->name(), "Untitled");
  EXPECT_EQ(session->Status(), "Scanning plug-ins");
  session->SetInstalled({faulty}, true);
  EXPECT_TRUE(session->scanning());
  EXPECT_EQ(session->Status(), "Choose an instrument");
  const auto bare = [&] {
    return std::ranges::none_of(session->song().tracks,
                                [](const auto& track) { return track.instrument.has_value(); });
  };
  session->SetInstalled({faulty, example});
  EXPECT_TRUE(bare());
  EXPECT_FALSE(session->changed());
  EXPECT_EQ(session->Status(), "Choose an instrument");
  session->AddTrack();
  session->SetInstalled({faulty, example});  // As when a folder of plug-ins is added.
  EXPECT_TRUE(bare());
  session->Undo();
  EXPECT_TRUE(bare());
  session->SetInstrument(faulty);
  session->AddTrack();
  EXPECT_EQ(session->instrument(), nullptr);  // Whatever the last choice was.
  session->New();
  EXPECT_TRUE(bare());
}

TEST_F(SessionTest, OffersOurInstrumentsFirst) {
  auto theirs = example;
  theirs.name = "Another";
  theirs.manufacturerName = "Somebody";
  theirs.fileOrIdentifier = "/another";
  session->SetInstalled({theirs, effect, faulty, example});
  juce::StringArray names;
  for (const auto& each : session->Instruments()) names.add(each.name);
  EXPECT_EQ(names.joinIntoString(" "), "Example Faulty Another");
}

TEST_F(SessionTest, SaysWhenThereIsNothingToPlay) {
  session->SetInstalled({});
  EXPECT_EQ(session->Status(), "No instruments found");
  session->SetInstalled({example});  // Later.
  EXPECT_EQ(session->Status(), "Choose an instrument");
}

TEST_F(SessionTest, SavesAndOpensWithThePluginsLatestSettings) {
  Begin();
  EXPECT_TRUE(session->changed());
  Press(Fault::kTurnsQuietly);
  EXPECT_FALSE(Until([] { return false; }, 1));
  const auto before = Settings();
  ASSERT_TRUE(Save(song).wasOk());
  EXPECT_NE(Settings(), before);
  EXPECT_FALSE(session->changed());
  EXPECT_EQ(session->name(), "Song");
  EXPECT_EQ(session->folder(), song);
  const auto saved = session->song();

  session = Start();
  ASSERT_TRUE(session->Open(song).wasOk());
  EXPECT_EQ(session->song(), saved);
  EXPECT_EQ(session->name(), "Song");
  EXPECT_EQ(session->Status(), "Scanning for Faulty");
  session->SetInstalled({example}, true);
  EXPECT_EQ(session->Status(), "Scanning for Faulty");  // And not that it isn't installed.
  session->SetInstalled({faulty, example}, true);
  ASSERT_TRUE(Playing());
  session->SetInstalled({faulty, example});
  EXPECT_FALSE(session->scanning());
  ASSERT_TRUE(Playing());
  EXPECT_FALSE(Until([&] { return session->changed(); }, 1));  // It is as it was.
  EXPECT_EQ(session->song(), saved);
}

TEST_F(SessionTest, EndsAScanWithTheCopyThatASongAlwaysHas) {
  auto copy = faulty;
  const juce::File first(faulty.fileOrIdentifier);
  const auto second = home.getChildFile("Second").getChildFile(first.getFileName());
  ASSERT_TRUE(second.getParentDirectory().createDirectory().wasOk());
  ASSERT_TRUE(first.isDirectory() ? first.copyDirectoryTo(second) : first.copyFileTo(second));
  copy.fileOrIdentifier = second.getFullPathName();
  const auto file = [&] { return session->engine().tracks().at(1).plugin.fileOrIdentifier; };
  Begin();
  ASSERT_TRUE(Save(song).wasOk());

  session = Start();
  ASSERT_TRUE(session->Open(song).wasOk());
  session->SetInstalled({copy}, true);
  ASSERT_TRUE(Playing());
  EXPECT_EQ(file(), copy.fileOrIdentifier);
  Turn();
  CatchUp();
  const auto turned = Settings();
  session->SetInstalled({copy, faulty});
  EXPECT_TRUE(Until([&] { return file() == faulty.fileOrIdentifier; }, 5));
  ASSERT_TRUE(Playing());
  CatchUp();
  EXPECT_EQ(Settings(), turned);
  session->SetInstalled({faulty, copy});  // A later look leaves what plays alone.
  EXPECT_FALSE(Until([&] { return file() != faulty.fileOrIdentifier; }, 1));
}

TEST_F(SessionTest, TakesNoOtherPluginForItsOwnWhileThereMayBeABetter) {
  Begin();
  ASSERT_TRUE(Save(song).wasOk());
  session = Start();
  ASSERT_TRUE(session->Open(song).wasOk());
  auto renamed = faulty;
  renamed.name = "Faulty 2";
  session->SetInstalled({renamed}, true);
  EXPECT_TRUE(session->engine().tracks().empty());
  session->SetInstalled({renamed});  // It will do if there is none.
  EXPECT_TRUE(session->engine().tracks().contains(1));
}

TEST_F(SessionTest, SaysThatAPluginLoadsOnceItIsFound) {
  session->SetInstalled({faulty}, true);
  session->SetInstrument(faulty);
  EXPECT_EQ(session->Status(), "Loading Faulty");
}

TEST_F(SessionTest, TurningAKnobIsAChange) {
  Begin();
  ASSERT_TRUE(Save(song).wasOk());
  Turn();
  EXPECT_TRUE(session->changed());
}

TEST_F(SessionTest, SoIsOneThatThePluginSaysNothingOf) {
  Begin();
  ASSERT_TRUE(Save(song).wasOk());
  Press(Fault::kTurnsQuietly);
  ASSERT_TRUE(Until([&] {
    session->Fetch([] {});
    return session->changed();
  }));
}

TEST_F(SessionTest, KeepsTheSettingsOfAPluginThatIsNotHere) {
  Begin();
  ASSERT_TRUE(Save(song).wasOk());
  const auto saved = session->song();
  session = Start();
  session->SetInstalled({example});
  ASSERT_TRUE(session->Open(song).wasOk());
  EXPECT_EQ(session->Status(), "Faulty isn't installed");
  EXPECT_FALSE(session->playing());
  const auto copy = home.getChildFile("Copy.mqstudio");
  ASSERT_TRUE(Save(copy).wasOk());
  EXPECT_EQ(session->song(), saved);
  session->SetInstalled({example, faulty});
  EXPECT_TRUE(Playing());
}

TEST_F(SessionTest, KeepsWorkUntilItIsSaved) {
  Begin();
  Keep();
  EXPECT_TRUE(project::HasAutosave(untitled));
  Turn();
  Keep();
  const auto work = session->song();

  session = Start();  // As after a crash.
  EXPECT_TRUE(project::HasAutosave(untitled));
  ASSERT_TRUE(session->Recover(untitled).wasOk());
  EXPECT_EQ(session->song(), work);
  EXPECT_TRUE(session->changed());
  EXPECT_FALSE(session->folder());
  EXPECT_TRUE(project::HasAutosave(untitled));  // Still, as it is saved nowhere else.

  ASSERT_TRUE(Save(song).wasOk());
  EXPECT_FALSE(project::HasAutosave(untitled));
  EXPECT_FALSE(project::HasAutosave(song));
}

TEST_F(SessionTest, KeepsWorkOnASavedSongBesideIt) {
  Begin();
  ASSERT_TRUE(Save(song).wasOk());
  Switch(example);
  Keep();
  EXPECT_TRUE(project::HasAutosave(song));
  EXPECT_FALSE(project::HasAutosave(untitled));

  session = Start();
  ASSERT_TRUE(session->Recover(song).wasOk());
  EXPECT_EQ(session->instrument()->name, "Example");
  EXPECT_EQ(session->folder(), song);
  EXPECT_TRUE(session->changed());

  const auto copy = home.getChildFile("Copy.mqstudio");
  ASSERT_TRUE(Save(copy).wasOk());
  EXPECT_FALSE(project::HasAutosave(song));  // The copy has it now.
}

TEST_F(SessionTest, AutosavesOnlyWhatChanged) {
  session->SetInstalled({example});
  Keep();
  EXPECT_FALSE(project::HasAutosave(untitled));
  session->SetInstrument(example);
  ASSERT_TRUE(Save(song).wasOk());
  session->SetInstrument(example);  // Which it has already.
  Keep();
  EXPECT_FALSE(project::HasAutosave(untitled));
}

TEST_F(SessionTest, SaysWhenItCannotKeepTheWork) {
  ASSERT_TRUE(home.createDirectory().wasOk());
  ASSERT_TRUE(untitled.create().wasOk());  // A file is in the way.
  Begin();
  Keep();
  EXPECT_TRUE(session->Alert().startsWith("Autosave failed: "));
  ASSERT_TRUE(untitled.deleteFile());
  Keep();
  EXPECT_EQ(session->Alert(), "");
}

TEST_F(SessionTest, KeepsTheWorkAgainOnceItCan) {
  Begin();
  Keep();
  const auto autosave = untitled.findChildFiles(juce::File::findFiles, false)[0];
  ASSERT_TRUE(autosave.deleteFile() && autosave.getChildFile("in the way").createDirectory());
  Turn();
  Keep();
  EXPECT_TRUE(session->Alert().startsWith("Autosave failed"));
  ASSERT_TRUE(autosave.deleteRecursively() && autosave.replaceWithText("old"));
  Keep();
  project::Project kept;
  ASSERT_TRUE(project::OpenAutosave(untitled, kept).wasOk());
  EXPECT_EQ(kept, session->song());
}

TEST_F(SessionTest, TheNextSongTakesNothingFromTheLast) {
  Begin();
  Keep();
  session->New();
  EXPECT_FALSE(session->changed());
  EXPECT_FALSE(project::HasAutosave(untitled));
  EXPECT_EQ(session->instrument(), nullptr);
  EXPECT_FALSE(Until([&] { return session->changed(); }, 1));
}

TEST_F(SessionTest, ASongThatCannotBeOpenedChangesNothing) {
  Begin();
  Keep();
  const auto before = session->song();
  EXPECT_TRUE(session->Open(home.getChildFile("Nowhere.mqstudio")).failed());
  EXPECT_TRUE(session->Recover(home.getChildFile("Nowhere.mqstudio")).failed());
  EXPECT_EQ(session->song(), before);
  EXPECT_TRUE(session->changed());
  EXPECT_TRUE(session->playing());
  EXPECT_TRUE(project::HasAutosave(untitled));
}

TEST_F(SessionTest, OpeningASongAgainGoesBackToHowItWasSaved) {
  Begin();
  ASSERT_TRUE(Save(song).wasOk());
  const auto saved = session->song();
  Turn();
  Keep();
  ASSERT_TRUE(session->Open(song).wasOk());
  EXPECT_EQ(session->song(), saved);
  EXPECT_FALSE(session->changed());
  EXPECT_FALSE(project::HasAutosave(song));
}

TEST_F(SessionTest, AFailedSaveKeepsTheWork) {
  Begin();
  Keep();
  EXPECT_TRUE(Save(juce::File("/dev/null/Song.mqstudio")).failed());
  EXPECT_TRUE(session->changed());
  EXPECT_FALSE(session->folder());
  EXPECT_TRUE(project::HasAutosave(untitled));
}

TEST_F(SessionTest, KeepsWorkAfterASaveThatCouldNotReplaceTheSong) {
  Begin();
  ASSERT_TRUE(Save(song).wasOk());
  ASSERT_TRUE(session->Open(song).wasOk());
  ASSERT_TRUE(Playing());
  const auto saved = song.getChildFile("project.json");
  ASSERT_TRUE(saved.deleteFile() && saved.getChildFile("in the way").createDirectory().wasOk());
  EXPECT_TRUE(Save(song).failed());
  Turn();
  Keep();
  project::Project kept;
  ASSERT_TRUE(project::OpenAutosave(song, kept).wasOk());
  EXPECT_EQ(kept, session->song());
}

TEST_F(SessionTest, DiscardingLeavesNothingToRecover) {
  Begin();
  Keep();
  session->Discard();
  Keep();
  EXPECT_FALSE(project::HasAutosave(untitled));
}

TEST_F(SessionTest, APluginThatCrashesIsNamedAndCanBeTurnedOn) {
  Begin();
  Press(Fault::kAborts);
  ASSERT_TRUE(Until([&] { return session->off(); }));
  EXPECT_EQ(session->Status(), "Faulty crashed");
  session->TurnOn();
  EXPECT_EQ(session->Status(), "Loading Faulty");
  EXPECT_FALSE(session->off());
  ASSERT_TRUE(Playing());
  EXPECT_EQ(session->Status(), "");
}

TEST_F(SessionTest, SaysWhenAPluginCannotBeLoaded) {
  auto gone = faulty;
  gone.fileOrIdentifier = "/nonexistent/Faulty.vst3";
  session->SetInstalled({gone});
  session->SetInstrument(gone);
  ASSERT_TRUE(Until([&] { return session->off(); }));
  EXPECT_TRUE(session->Status().startsWith("Faulty failed to load: ")) << session->Status();
  session->TurnOn();  // Which tries again.
  EXPECT_EQ(session->Status(), "Loading Faulty");
}

TEST_F(SessionTest, SaysWhenTheEngineCannotRun) {
  session = Start(juce::File("/nonexistent/engine"));
  session->SetInstalled({faulty});
  session->SetInstrument(faulty);
  EXPECT_TRUE(Until([&] { return session->off(); }));
  EXPECT_EQ(session->Alert(), "Audio engine stopped");
  EXPECT_EQ(session->Status(), "");  // As it is no fault of that track's.
}

TEST_F(SessionTest, ChoosingAnotherInstrumentStartsItAfresh) {
  Begin();
  Turn();
  Switch(example);
  EXPECT_EQ(session->instrument()->name, "Example");
  EXPECT_TRUE(Settings().isEmpty());
  ASSERT_TRUE(Playing());
  EXPECT_TRUE(Until([&] { return !Settings().isEmpty(); }));
}

TEST_F(SessionTest, ComingBackToAnInstrumentBringsItsSoundBack) {
  Begin();
  Turn();
  const auto sound = Settings();
  Switch(example);
  ASSERT_TRUE(Playing());
  Switch(faulty);
  EXPECT_EQ(Settings(), sound);
  ASSERT_TRUE(Playing());
  EXPECT_FALSE(Until([&] { return Settings() != sound; }, 1));
  Switch(example);
  session->New();
  Switch(faulty);
  EXPECT_NE(Settings(), sound);  // That was another song's.
}

TEST_F(SessionTest, ComingBackBringsWhatAPluginNeverSaidHadChanged) {
  Begin();
  const auto before = Settings();
  Press(Fault::kTurnsQuietly);
  EXPECT_FALSE(Until([&] { return Settings() != before; }, 1));
  Switch(example);
  ASSERT_TRUE(Playing());
  Switch(faulty);
  EXPECT_NE(Settings(), before);
}

TEST_F(SessionTest, OnlyTheLastChoiceCounts) {
  Begin();
  session->SetInstrument(example);
  session->SetInstrument(faulty);  // The player thinks better of it.
  EXPECT_FALSE(
      Until([&] { return !session->playing() || session->instrument()->name != "Faulty"; }, 1));
}

TEST_F(SessionTest, AChoiceForTheLastSongIsNotForTheNext) {
  Begin();
  ASSERT_TRUE(Save(song).wasOk());
  session->SetInstrument(example);
  ASSERT_TRUE(session->Open(song).wasOk());
  EXPECT_FALSE(Until([&] { return session->instrument()->name != "Faulty"; }, 1));
  EXPECT_FALSE(session->changed());
}

TEST_F(SessionTest, AnotherSongsInstrumentIsNotTheFavourite) {
  Begin();
  ASSERT_TRUE(Save(song).wasOk());
  session = Start();
  session->SetInstalled({faulty, example});
  ASSERT_TRUE(session->Open(song).wasOk());
  EXPECT_EQ(session->favourite, "");
}

TEST_F(SessionTest, KeepsTheFirstSettingsOfAnInstrumentToo) {
  session->SetInstalled({faulty, example});
  session->SetInstrument(faulty);
  Keep();
  ASSERT_TRUE(Until([&] { return !Settings().isEmpty(); }));
  Keep();
  project::Project kept;
  ASSERT_TRUE(project::OpenAutosave(untitled, kept).wasOk());
  EXPECT_EQ(kept, session->song());
}

TEST_F(SessionTest, WaitsForAPluginThatIsSlowToSave) {
  Begin();
  Press(Fault::kTurnsQuietly);
  EXPECT_FALSE(Until([] { return false; }, 1));
  Press(Fault::kSlowWhenAsked);
  EXPECT_FALSE(Until([] { return false; }, 1));
  const auto before = Settings();
  std::optional<juce::Result> saved;
  session->Save(song, [&](const juce::Result& how) { saved = how; });
  EXPECT_EQ(session->Status(), "");
  session->Tick();
  EXPECT_EQ(session->Status(), "Waiting for Faulty");
  ASSERT_TRUE(Until([&] { return saved.has_value(); }));
  EXPECT_TRUE(saved->wasOk());
  EXPECT_NE(Settings(), before);
  EXPECT_EQ(session->Status(), "");
}

// The first track plays this again and again for 1,000 beats.
void Play(project::Project& song, const std::vector<engine::Note>& notes) {
  song.tracks.at(0).clips = {{.id = 9, .name = "", .length = 960, .notes = notes}};
  song.tracks.at(0).places = {{.clip = 9, .start = 0, .length = 960'000}};
}
// Without a gap.
void Sustain(project::Project& song) { Play(song, {{0, 960, 60}}); }

TEST_F(SessionTest, AnEditIsHeardAndCanBeTakenBackAndDoneAgain) {
  Begin();
  EXPECT_FALSE(session->engine().playing());
  const auto before = session->song();
  session->engine().PlaySong(0);
  session->Edit("Draw Note", [](auto& song) {
    song.tempo = {{0, 240}};
    Play(song, {{0, 240, 60}, {480, 240, 60}});
  });
  const auto after = session->song();
  EXPECT_NE(after, before);
  EXPECT_TRUE(session->changed());
  EXPECT_EQ(session->undoes(), "Draw Note");
  EXPECT_EQ(session->redoes(), "");
  EXPECT_TRUE(Sounds());

  session->Undo();
  EXPECT_EQ(session->song(), before);
  EXPECT_EQ(session->undoes(), "Load Faulty");
  EXPECT_EQ(session->redoes(), "Draw Note");
  EXPECT_TRUE(FallsSilent());
  session->Redo();
  EXPECT_EQ(session->song(), after);
  EXPECT_EQ(session->undoes(), "Draw Note");
  EXPECT_EQ(session->redoes(), "");
  EXPECT_TRUE(Sounds());
}

TEST_F(SessionTest, AClipTakenOffTheTimelineIsNotHeard) {
  Begin();
  session->Edit("one", Sustain);
  session->engine().PlaySong(0);
  ASSERT_TRUE(Sounds());
  session->Edit("two", [](auto& song) { song.tracks[0].places.clear(); });
  EXPECT_TRUE(FallsSilent());
}

TEST_F(SessionTest, AnotherEditIsInsteadOfWhatWasTakenBack) {
  Begin();
  session->Edit("one", [](auto& song) { song.tracks[0].name = "One"; });
  session->Undo();
  session->Edit("two", [](auto& song) { song.tracks[0].name = "Two"; });
  EXPECT_EQ(session->redoes(), "");
  session->Redo();
  EXPECT_EQ(session->song().tracks[0].name, "Two");
}

TEST_F(SessionTest, UndoLeavesTheKnobsWhereTheyAre) {
  Begin();
  session->Edit("one", [](auto& song) { song.tracks[0].name = "One"; });
  const auto before = Settings();
  Press(Fault::kTurnsItself);
  ASSERT_TRUE(Until([&] { return Settings() != before; }));
  const auto turned = Settings();
  EXPECT_EQ(session->undoes(), "one");  // As the player didn't.
  session->Undo();
  EXPECT_EQ(session->song().tracks[0].name, "Track 1");
  EXPECT_EQ(Settings(), turned);
  EXPECT_TRUE(session->playing());  // It was never loaded again.
  session->Redo();
  EXPECT_EQ(Settings(), turned);
}

TEST_F(SessionTest, AKnobIsAStepInOrderWithTheRest) {
  Begin();
  const auto first = Settings();
  Turn();
  const auto second = Settings();
  EXPECT_EQ(session->undoes(), "Change to Faulty");
  session->Edit("one", [](auto& song) { song.tracks[0].name = "One"; });
  Pause();
  Turn(Fault::kTurnsDown);
  const auto third = Settings();
  Hold();
  ASSERT_TRUE(Save(song).wasOk());

  Undo();
  EXPECT_EQ(Settings(), second);
  EXPECT_TRUE(Hears(0.75f));
  EXPECT_TRUE(session->changed());
  EXPECT_EQ(session->undoes(), "one");
  EXPECT_EQ(session->redoes(), "Change to Faulty");
  Undo();
  EXPECT_EQ(Settings(), second);
  Undo();
  EXPECT_EQ(Settings(), first);
  EXPECT_TRUE(Hears(0.25f));
  CatchUp();
  EXPECT_EQ(Settings(), first);
  EXPECT_EQ(session->undoes(), "Load Faulty");

  Redo();
  EXPECT_EQ(Settings(), second);
  Redo();
  EXPECT_EQ(session->song().tracks[0].name, "One");
  Redo();
  EXPECT_EQ(Settings(), third);
  EXPECT_TRUE(Hears(0.5f));
  EXPECT_EQ(session->redoes(), "");
}

TEST_F(SessionTest, ADragOfAKnobIsOneStep) {
  Begin();
  const auto before = Settings();
  int changes = 0;
  session->on_change = [&] { ++changes; };
  Press(Fault::kDrags);
  auto last = before;
  int heard = 0;
  ASSERT_TRUE(Until([&] {
    heard += Settings() != std::exchange(last, Settings()) ? 1 : 0;
    return heard > 1;
  }));
  EXPECT_FALSE(Until([] { return false; }, 2));  // It has ended.
  EXPECT_EQ(changes, 1);                         // For the menu.
  Undo();
  EXPECT_EQ(Settings(), before);
  EXPECT_EQ(session->undoes(), "Load Faulty");
}

TEST_F(SessionTest, AKnobIsInsteadOfWhatWasTakenBack) {
  Begin();
  session->Edit("one", [](auto& song) { song.tracks[0].name = "One"; });
  Undo();
  Turn();
  EXPECT_EQ(session->redoes(), "");
}

TEST_F(SessionTest, WhatAPluginSaysAsItIsRestoredTakesNothingFromRedo) {
  Begin();
  Turn();
  Undo();
  CatchUp();
  EXPECT_FALSE(Until([] { return false; }, 1));
  EXPECT_EQ(session->redoes(), "Change to Faulty");
  EXPECT_EQ(session->undoes(), "Load Faulty");
}

// The track goes and comes, and the steps before that are still of it.
TEST_F(SessionTest, AKnobIsTurnedBackOnATrackThatCameBack) {
  Begin();
  const auto first = Settings();
  Turn();
  const auto second = Settings();
  session->Edit("deleting", [](auto& song) { song.tracks.clear(); });
  ASSERT_TRUE(Until([&] { return session->song().tracks.empty(); }));
  Undo();
  ASSERT_EQ(session->song().tracks.size(), 1u);
  EXPECT_EQ(Settings(), second);
  Undo();  // As it loads.
  EXPECT_EQ(Settings(), first);
  ASSERT_TRUE(Playing());
  Hold();
  EXPECT_TRUE(Hears(0.25f));
  Redo();
  EXPECT_EQ(Settings(), second);
}

// It is heard of only as the plug-in hands over, when the undo has been asked for.
TEST_F(SessionTest, AKnobTurnedJustBeforeAnUndoIsWhatThatIsOf) {
  Begin();
  AddATrack();
  ASSERT_TRUE(Until([&] { return session->playing(); }));
  ASSERT_TRUE(Until([&] { return !session->song().tracks[1].instrument->settings->isEmpty(); }));
  const auto before = session->song().tracks[1].instrument->settings;
  Press(Fault::kTurnsUp);
  std::this_thread::sleep_for(std::chrono::milliseconds(500));  // It has said so, unheard.
  Undo();
  ASSERT_EQ(session->song().tracks.size(), 2u);
  EXPECT_EQ(session->song().tracks[1].instrument->settings, before);
  EXPECT_EQ(session->redoes(), "Change to Faulty");
}

TEST_F(SessionTest, AKnobTurnedJustBeforeARedoLeavesNothingToRedo) {
  Begin();
  session->Edit("deleting", [](auto& song) { song.tracks.clear(); });
  ASSERT_TRUE(Until([&] { return session->song().tracks.empty(); }));
  Undo();
  ASSERT_TRUE(Playing());
  Press(Fault::kTurnsUp);
  std::this_thread::sleep_for(std::chrono::milliseconds(500));
  Redo();
  EXPECT_EQ(session->song().tracks.size(), 1u);
  EXPECT_EQ(session->undoes(), "Change to Faulty");
  EXPECT_EQ(session->redoes(), "");
}

TEST_F(SessionTest, KeepsOnlySoMuchOfTheSettingsInItsSteps) {
  Begin();
  session->most_settings = 5 * Settings().getSize() / 2;
  int edits = 0;
  for (const auto fault : {Fault::kTurnsUp, Fault::kTurnsDown, Fault::kTurnsUp}) {
    Turn(fault);
    session->Edit("one", [&](auto& song) { song.tracks[0].name = juce::String(++edits); });
    Pause();
  }
  juce::StringArray steps;
  for (; session->undoes().isNotEmpty(); Undo()) steps.add(session->undoes());
  // The song's own are all there, and the oldest turn isn't.
  EXPECT_EQ(steps.joinIntoString(", "),
            "one, Change to Faulty, one, Change to Faulty, one, Load Faulty");
}

TEST_F(SessionTest, KeepsTheLastStepHoweverLargeItsSettings) {
  Begin();
  session->most_settings = 1;
  Turn();
  session->Edit("one", [](auto& song) { song.tracks[0].name = "One"; });
  Turn(Fault::kTurnsDown);
  EXPECT_EQ(session->undoes(), "Change to Faulty");
  Undo();
  EXPECT_EQ(session->undoes(), "one");
  Undo();
  EXPECT_EQ(session->undoes(), "Load Faulty");
}

TEST_F(SessionTest, AKnobInTheWindowOfAnEffectIsAStepThatItsKeysUndoAndRedo) {
  engine::testing::Screen screen;
  session = Start();  // On that.
  session->SetInstalled({faulty, effect});
  session->AddEffect(engine::kMix, effect);
  const int id = session->song().effects.at(0).id;
  ASSERT_TRUE(Until([&] { return session->playing(id); }));
  const auto settings = [&] { return session->song().effects.at(0).plugin.settings; };
  ASSERT_TRUE(Until([&] { return !settings()->isEmpty(); }));
  const auto before = settings();
  session->ShowEditor(id);
  const auto title = effect.name.toStdString();
  ASSERT_TRUE(Until([&] { return screen.Shows(title); }));
  // On its first slider, and not so often that it is a double-click.
  bool turned = false;
  for (int i = 0; i < 20 && !turned; ++i) {
    screen.ClickInto(title, screen.SizeOf(title).first * 2 / 5, 20);
    turned = Until([&] { return settings() != before; }, 1);
  }
  ASSERT_TRUE(turned);
  CatchUp();
  EXPECT_EQ(session->undoes(), "Change to " + effect.name);
  Undo();
  CatchUp();
  EXPECT_EQ(settings(), before);
  EXPECT_EQ(session->undoes(), "Add " + effect.name);
  // By the keys too, which go to the plug-in since that click.
  const auto type = [&](bool shift) {
    for (const bool down : {true, false}) {
      if (down) screen.Hold("Control_L", true);
      if (shift) screen.Hold("Shift_L", down);
      screen.Hold("z", down);
      if (!down) screen.Hold("Control_L", false);
    }
  };
  type(true);
  EXPECT_TRUE(Until([&] { return settings() != before; }, 5));
  CatchUp();
  type(false);
  EXPECT_TRUE(Until([&] { return settings() == before; }, 5));
  CatchUp();
  EXPECT_EQ(session->redoes(), "Change to " + effect.name);
  // And once, in a window that is opened again, where the plug-in hasn't the keys yet.
  screen.Close(title);
  ASSERT_TRUE(Until([&] { return !screen.Shows(title); }));
  session->ShowEditor(id);
  ASSERT_TRUE(Until([&] { return screen.Shows(title); }));
  CatchUp();
  type(true);
  EXPECT_TRUE(Until([&] { return settings() != before; }, 5));
  CatchUp();
  type(false);
  EXPECT_TRUE(Until([&] { return settings() == before; }, 5));
  CatchUp();
  EXPECT_EQ(session->undoes(), "Add " + effect.name);
}

// Which nobody hears of until it is asked.
TEST_F(SessionTest, RedoBringsBackWhatThePluginChangedQuietlyToo) {
  Begin();
  Turn();
  const auto quiet = Settings();
  Pause();
  Turn(Fault::kTurnsDown);
  Pause();  // It is asked once more.
  Press(Fault::kTurnsQuietly);
  Pause();
  ASSERT_NE(Settings(), quiet);
  Undo();
  Redo();
  EXPECT_EQ(Settings(), quiet);
}

TEST_F(SessionTest, AKnobTurnedJustBeforeAnUndoOfAnotherTurnIsWhatThatIsOf) {
  Begin();
  Turn();
  const auto first = Settings();
  Pause();
  Press(Fault::kTurnsDown);
  std::this_thread::sleep_for(std::chrono::milliseconds(500));  // It has said so, unheard.
  Undo();
  EXPECT_EQ(Settings(), first);
  EXPECT_EQ(session->undoes(), "Change to Faulty");
}

TEST_F(SessionTest, ATakeAndADragAreAStepEachThoughBothGoOn) {
  Begin();
  const auto before = Settings();
  const int take = session->NewTake();
  const auto record = [&] { session->Edit("Record", Exclaim, take); };
  record();
  Press(Fault::kDrags);
  auto last = before;
  for (int i = 0; i < 2; ++i) {
    ASSERT_TRUE(Until([&] { return Settings() != std::exchange(last, Settings()); }));
    record();
  }
  EXPECT_FALSE(Until([] { return false; }, 2));  // The drag has ended.
  EXPECT_EQ(session->undoes(), "Change to Faulty");
  Undo();
  EXPECT_EQ(Settings(), before);
  EXPECT_EQ(session->undoes(), "Record");
  Undo();
  EXPECT_EQ(session->undoes(), "Load Faulty");
}

TEST_F(SessionTest, AKnobTurnedBetweenTwoEditsOfAGroupPartsThem) {
  Begin();
  const int group = session->NewGroup();
  session->Edit("one", Exclaim, group);
  Turn();
  session->Edit("two", Exclaim, group);
  EXPECT_EQ(session->undoes(), "two");
  Undo();
  EXPECT_EQ(session->undoes(), "Change to Faulty");
}

TEST_F(SessionTest, AKnobIsTurnedBackInAPluginThatIsNotHere) {
  Begin();
  const auto before = Settings();
  Turn();
  session->Edit("deleting", [](auto& song) { song.tracks.clear(); });
  ASSERT_TRUE(Until([&] { return session->song().tracks.empty(); }));
  session->SetInstalled({});
  Undo();
  Undo();
  EXPECT_EQ(Settings(), before);
}

TEST_F(SessionTest, AKnobForgetsTheSoundsThatOnlyRedoCouldBringBack) {
  Begin();
  AddATrack();
  const auto before = session->remembered();
  Undo();
  EXPECT_EQ(session->remembered(), before + 1);
  Turn();
  EXPECT_EQ(session->remembered(), before);
}

TEST_F(SessionTest, UndoBringsBackATrackWithItsLatestSound) {
  Begin();
  Press(Fault::kTurnsQuietly);  // Which nobody hears of until it is asked.
  EXPECT_FALSE(Until([] { return false; }, 1));
  const auto before = Settings();
  session->Edit("Delete Track 1", [](auto& song) { song.tracks.clear(); });
  ASSERT_TRUE(Until([&] { return session->song().tracks.empty(); }));
  EXPECT_TRUE(session->engine().tracks().empty());
  session->Undo();
  ASSERT_EQ(session->song().tracks.size(), 1u);
  EXPECT_NE(Settings(), before);
  EXPECT_TRUE(Playing());
}

// A quick undo is of the last thing done, even if that waits for a plug-in.
TEST_F(SessionTest, EditsAndUndoHappenInTheirOrder) {
  Begin();
  session->Edit("one", [](auto& song) { song.tracks[0].name = "One"; });
  session->Edit("deleting", [](auto& song) { song.tracks.clear(); });
  session->Undo();
  session->Edit("two", [](auto& song) { song.tracks.at(0).name += " two"; });
  ASSERT_TRUE(Until([&] { return session->undoes() == "two"; }));
  EXPECT_EQ(session->song().tracks.at(0).name, "One two");
}

TEST_F(SessionTest, UndoTakesBackAnInstrumentAndItsSound) {
  Begin();
  Turn();
  const auto sound = Settings();
  Switch(example);
  EXPECT_EQ(session->undoes(), "Load Example");
  ASSERT_TRUE(Playing());
  session->Undo();
  ASSERT_TRUE(Until([&] { return session->instrument()->name == "Faulty"; }));
  EXPECT_EQ(Settings(), sound);
  EXPECT_TRUE(Playing());
  session->Redo();
  ASSERT_TRUE(Until([&] { return session->instrument()->name == "Example"; }));
  EXPECT_TRUE(Playing());
}

TEST_F(SessionTest, AnotherInstrumentPlaysTheSameNotes) {
  Begin();
  session->Edit("one", Sustain);
  Switch(example);
  ASSERT_TRUE(Playing());
  session->engine().PlaySong(0);
  EXPECT_TRUE(Sounds());
}

TEST_F(SessionTest, EachTrackPlaysItsOwn) {
  Begin();
  const int id = session->NewId();
  EXPECT_EQ(id, 2);
  session->Edit("Add Track", [&](auto& song) {
    song.tracks.push_back({"Track 2", project::Describe(example), id});
    song.tracks.push_back({"Track 3", {}, session->NewId()});
  });
  EXPECT_TRUE(Until([&] {
    const auto& tracks = session->engine().tracks();
    return tracks.contains(2) && tracks.at(2).state == engine::Engine::State::kPlaying;
  }));
  EXPECT_EQ(session->engine().tracks().at(2).plugin.name, "Example");
  EXPECT_FALSE(session->engine().tracks().contains(3));
  // Its settings go to it, wherever it is now.
  session->Edit("moving a track",
                [](auto& song) { std::swap(song.tracks.at(0), song.tracks.at(1)); });
  EXPECT_TRUE(Until([&] { return !session->song().tracks[0].instrument->settings->isEmpty(); }));
  EXPECT_EQ(session->song().tracks[0].id, 2);
  EXPECT_TRUE(session->engine().tracks().contains(1));
}

TEST_F(SessionTest, ChoosingARenamedInstrumentThatPlaysKeepsItsSound) {
  Begin();
  Turn();
  ASSERT_TRUE(Save(song).wasOk());
  const auto sound = Settings();
  auto old = session->song();
  old.tracks[0].instrument->name = "What it was called";
  ASSERT_TRUE(project::Save(old, song).wasOk());
  ASSERT_TRUE(session->Open(song).wasOk());
  ASSERT_TRUE(Playing());
  session->SetInstrument(faulty);
  EXPECT_FALSE(Until([&] { return !session->playing(); }, 1));
  EXPECT_EQ(Settings(), sound);
}

TEST_F(SessionTest, ChoosingTheOtherCopyOfAPluginLoadsThatOne) {
  auto broken = faulty;
  broken.fileOrIdentifier = "/nonexistent/Faulty.vst3";
  for (const auto& installed :
       {juce::Array<juce::PluginDescription>{faulty, broken}, {broken, faulty}}) {
    session = Start();
    session->SetInstalled(installed);
    session->SetInstrument(faulty);
    session->SetInstrument(broken);
    ASSERT_TRUE(Until([&] { return session->off(); }));
    session->SetInstrument(faulty);
    EXPECT_TRUE(Playing());
    ASSERT_TRUE(Save(song).wasOk());
    session->New();
    ASSERT_TRUE(session->Open(song).wasOk());
    EXPECT_TRUE(Playing());
  }
}

TEST_F(SessionTest, SavingWaitsForEveryEditBeforeIt) {
  Begin();
  AddATrack();
  session->Edit("deleting", DeleteTheFirst);
  session->Edit("deleting", DeleteTheFirst);
  ASSERT_TRUE(Save(song).wasOk());
  project::Project saved;
  ASSERT_TRUE(project::Open(song, saved).wasOk());
  EXPECT_TRUE(saved.tracks.empty());
  EXPECT_FALSE(session->changed());
}

TEST_F(SessionTest, DeletingATrackWaitsOnlyForItsOwnPlugin) {
  Begin();
  AddATrack();
  session->engine().Play(2, juce::MidiMessage::noteOn(1, Fault::kSlowWhenAsked, juce::uint8{100}));
  Wait(7);  // It has been asked as often as it said so.
  session->Edit("deleting", DeleteTheFirst);
  EXPECT_TRUE(Until([&] { return session->song().tracks.size() == 1; }, 2));
}

TEST_F(SessionTest, MovingAPluginToAnotherTrackTakesItsLatestSound) {
  Begin();
  Press(Fault::kTurnsQuietly);
  EXPECT_FALSE(Until([] { return false; }, 1));
  const auto before = Settings();
  session->Edit("moving", [](auto& song) { song.tracks[0].id = 5; });
  ASSERT_TRUE(Until([&] { return session->song().tracks[0].id == 5; }));
  EXPECT_NE(Settings(), before);
}

TEST_F(SessionTest, UndoTakesBackAChoiceThatStillWaits) {
  Begin();
  ASSERT_TRUE(Save(song).wasOk());
  ASSERT_TRUE(session->Open(song).wasOk());
  ASSERT_TRUE(Playing());
  Answers dialogs;
  Files files(*session, dialogs);
  Transport transport(*session);
  Arrangement arrangement(*session, transport);
  Commands commands(*session, files, transport, arrangement);
  juce::Component window;
  session->SetInstrument(example);
  EXPECT_TRUE(session->waits());
  commands.keys().keyPressed({'z', juce::ModifierKeys::commandModifier, 0}, &window);
  ASSERT_TRUE(Until([&] { return !session->waits(); }));
  EXPECT_EQ(session->instrument()->name, "Faulty");
  EXPECT_EQ(session->redoes(), "Load Example");
}

TEST_F(SessionTest, DiscardingAlsoLetsGoOfAChangeThatWaits) {
  Begin();
  session->Edit("deleting", DeleteTheFirst);
  session->Discard();
  EXPECT_FALSE(Until([&] { return session->changed(); }, 1));
}

TEST_F(SessionTest, OnlyTheLastOfTwoQueuedChoicesCounts) {
  Begin();
  Switch(example);
  ASSERT_TRUE(Playing());
  session->Undo();  // Which waits.
  session->SetInstrument(example);
  session->SetInstrument(faulty);
  ASSERT_TRUE(Until([&] { return !session->waits(); }));
  EXPECT_EQ(session->instrument()->name, "Faulty");
  EXPECT_EQ(session->redoes(), "Load Example");
}

TEST_F(SessionTest, ForgetsASoundThatCannotComeBack) {
  Begin();
  const auto before = session->remembered();
  AddATrack();
  session->Undo();
  ASSERT_TRUE(Until([&] { return session->song().tracks.size() == 1; }));
  EXPECT_EQ(session->remembered(), before + 1);  // For Redo.
  session->Edit("one", [](auto& song) { song.tracks[0].name = "One"; });
  EXPECT_EQ(session->remembered(), before);
}

TEST_F(SessionTest, ForgetsTheSoundOfATrackWhoseUndoHasExpired) {
  Begin();
  AddATrack();
  const auto before = session->remembered();
  session->Edit("deleting", [](auto& song) { song.tracks.pop_back(); });
  ASSERT_TRUE(Until([&] { return session->song().tracks.size() == 1; }));
  EXPECT_EQ(session->remembered(), before + 1);
  for (size_t i = 0; i < Session::kMostSteps - 1; ++i)
    session->Edit("renaming", [&](auto& song) { song.tracks[0].name = juce::String(i); });
  EXPECT_EQ(session->remembered(), before + 1);  // Undo still could.
  session->Edit("one more", [](auto& song) { song.tracks[0].name = "Last"; });
  EXPECT_EQ(session->remembered(), before);
}

// Or it would get the sound of the one that had it.
TEST_F(SessionTest, AnIdIsNeverUsedAgain) {
  Begin();
  const auto add = [&] {
    const int id = session->NewId();
    session->Edit("Add Track",
                  [&](auto& song) { song.tracks.push_back({"", project::Describe(faulty), id}); });
    return id;
  };
  EXPECT_EQ(add(), 2);
  session->Undo();
  EXPECT_EQ(add(), 3);
}

TEST_F(SessionTest, ALoopCanBeOff) {
  Begin();
  session->Edit("one", [](auto& song) {
    song.loop = engine::Loop{0, 240};
    song.loops = false;
  });
  session->engine().PlaySong(0);
  EXPECT_TRUE(Until([&] { return session->engine().position() > 480; }));
  session->Edit("two", [](auto& song) { song.loops = true; });
  session->engine().PlaySong(0);
  ASSERT_TRUE(Until([&] { return session->engine().position() < 240; }));
  EXPECT_FALSE(Until([&] { return session->engine().position() > 240; }, 1));
}

TEST_F(SessionTest, RefusesAnEditThatCouldNotBeSaved) {
  Begin();
  const auto before = session->song();
  session->Edit("breaking it", [](auto& song) { song.tracks.push_back(song.tracks[0]); });
  EXPECT_EQ(session->song(), before);
  EXPECT_NE(session->undoes(), "breaking it");
}

TEST_F(SessionTest, SaysWhyItRefusesAnEditUntilTheNext) {
  Begin();
  const auto before = session->song();
  session->Edit("a long repeat", [](auto& song) {
    Sustain(song);
    song.tracks[0].clips[0].length = project::kShortestClip;
    song.tracks[0].places[0].length = project::kLongest;
  });
  EXPECT_EQ(session->song(), before);
  EXPECT_TRUE(session->Alert().contains("Too many notes")) << session->Alert();
  session->Edit("one", [](auto& song) { song.tracks[0].name = "One"; });
  EXPECT_EQ(session->Alert(), "");
}

TEST_F(SessionTest, AnEditThatChangesNothingIsNoStep) {
  Begin();
  session->Edit("nothing", [](auto&) {});
  EXPECT_NE(session->undoes(), "nothing");
}

TEST_F(SessionTest, RemembersOnlySoManySteps) {
  Begin();
  for (size_t i = 0; i < 2 * Session::kMostSteps; ++i)
    session->Edit("renaming", [&](auto& song) { song.tracks[0].name = juce::String(i); });
  for (size_t i = 0; i < Session::kMostSteps; ++i) session->Undo();
  EXPECT_EQ(session->undoes(), "");
  EXPECT_EQ(session->song().tracks[0].name, juce::String(Session::kMostSteps - 1));
}

TEST_F(SessionTest, UndoStopsAtTheSongThatIsOpen) {
  Begin();
  session->Edit("one", Sustain);
  session->engine().PlaySong(0);
  session->New();
  EXPECT_FALSE(session->engine().playing());
  EXPECT_EQ(session->undoes(), "");
  const auto before = session->song();
  session->Undo();
  EXPECT_EQ(session->song(), before);
}

TEST_F(SessionTest, AnEditOfTheLastSongIsNotForTheNext) {
  Begin();
  ASSERT_TRUE(Save(song).wasOk());
  session->Edit("deleting", [](auto& song) { song.tracks.clear(); });
  ASSERT_TRUE(session->Open(song).wasOk());
  EXPECT_FALSE(Until([&] { return session->song().tracks.empty(); }, 1));
  EXPECT_FALSE(session->changed());
  session->Edit("one", [](auto& song) { song.tracks[0].name = "One"; });
  EXPECT_EQ(session->song().tracks[0].name, "One");
}

TEST_F(SessionTest, AnOpenedSongPlaysAsItWasSaved) {
  Begin();
  session->Edit("one", [](auto& song) {
    Sustain(song);
    song.loop = engine::Loop{0, 960};
    song.tracks[0].id = 5;
  });
  ASSERT_TRUE(Save(song).wasOk());
  session = Start();
  ASSERT_TRUE(session->Open(song).wasOk());
  EXPECT_EQ(session->NewId(), 10);           // After its clip's.
  session->SetInstalled({faulty, example});  // Later than its notes.
  ASSERT_TRUE(Playing());
  session->engine().PlaySong(0);
  EXPECT_TRUE(Sounds());
  EXPECT_FALSE(Until([&] { return session->engine().position() > 960; }, 1));
}

// How many a track plays, wherever they are.
void Lengthen(project::Project& song) {
  auto& track = song.tracks.at(0);
  if (track.clips.empty()) Play(song, {});
  auto notes = *track.clips[0].notes;
  notes.push_back({static_cast<engine::Tick>(notes.size()), 1});
  track.clips[0].notes = std::move(notes);
}

TEST_F(SessionTest, EditsOfAGroupAreOneStep) {
  const auto notes = [&] {
    const auto& clips = session->song().tracks[0].clips;
    return clips.empty() ? 0 : std::ssize(*clips[0].notes);
  };
  for (int i = 0; i < 3; ++i) session->Edit("Record", Lengthen, 7);
  session->Edit("Record", Lengthen, 8);
  EXPECT_EQ(notes(), 4);
  session->Undo();
  EXPECT_EQ(notes(), 3);
  session->Undo();
  EXPECT_EQ(notes(), 0);
  EXPECT_EQ(session->undoes(), "");
  session->Redo();
  EXPECT_EQ(notes(), 3);
}

TEST_F(SessionTest, AGroupIsBrokenByWhatComesBetween) {
  const auto rename = [](auto& song) { song.tracks[0].name = "Lead"; };
  session->Edit("Record", Lengthen, 7);
  session->Edit("renaming", rename);
  session->Edit("Record", Lengthen, 7);
  session->Undo();
  EXPECT_EQ(session->undoes(), "renaming");
  session->Undo();
  EXPECT_EQ(session->undoes(), "Record");
  // What was taken back is gone, but not what was before it.
  session->Edit("Record", Lengthen, 7);
  EXPECT_EQ(session->redoes(), "");
  session->Undo();
  EXPECT_EQ(session->undoes(), "Record");
}

TEST_F(SessionTest, ATrackThatComesIsTheOneToPlay) {
  Begin();
  EXPECT_EQ(session->track(), 1);
  session->AddTrack();
  ASSERT_EQ(session->song().tracks.size(), 2u);
  EXPECT_EQ(session->track(), 2);
  EXPECT_EQ(session->song().tracks[1].name, "Track 2");
  EXPECT_EQ(session->undoes(), "Add Track");
  int changes = 0;
  session->on_change = [&] { ++changes; };
  session->Select(1);
  EXPECT_EQ(session->track(), 1);
  EXPECT_EQ(changes, 1);
  session->Select(1);
  session->Select(9);
  EXPECT_EQ(session->track(), 1);
  EXPECT_EQ(changes, 1);
  session->on_change = [] {};
  session->Undo();
  EXPECT_EQ(session->track(), 1);
  ASSERT_TRUE(Until([&] { return session->song().tracks.size() == 1; }));
  session->Redo();
  EXPECT_EQ(session->track(), 2);
}

TEST_F(SessionTest, DeletingATrackLeavesTheOneInItsPlace) {
  session->AddTrack();
  session->AddTrack();
  session->Select(2);
  session->DeleteTrack();
  EXPECT_EQ(session->undoes(), "Delete Track 2");
  EXPECT_EQ(session->track(), 3);
  session->DeleteTrack();
  EXPECT_EQ(session->track(), 1);
  session->DeleteTrack();
  EXPECT_EQ(session->track(), 0);
  EXPECT_EQ(session->instrument(), nullptr);
  session->DeleteTrack();
  EXPECT_EQ(session->undoes(), "Delete Track 1");
  session->Undo();
  EXPECT_EQ(session->track(), 1);
}

TEST_F(SessionTest, AnInstrumentForASongWithoutATrackBringsOne) {
  Begin();
  session->DeleteTrack();
  ASSERT_TRUE(Until([&] { return session->song().tracks.empty(); }));
  session->SetInstrument(example);
  ASSERT_EQ(session->song().tracks.size(), 1u);
  EXPECT_EQ(session->track(), 2);  // As 1 may yet come back.
  ASSERT_NE(session->instrument(), nullptr);
  EXPECT_EQ(session->instrument()->name, "Example");
}

TEST_F(SessionTest, KeysAndTheInstrumentGoToTheTrackThatIsChosen) {
  Begin();
  AddATrack();
  EXPECT_EQ(session->track(), 2);
  Switch(example);
  EXPECT_EQ(session->song().tracks[0].instrument->name, "Faulty");
  EXPECT_EQ(session->song().tracks[1].instrument->name, "Example");
  ASSERT_TRUE(Playing());
  session->Select(1);
  EXPECT_EQ(session->instrument()->name, "Faulty");
  Press(Fault::kAborts);  // Which only that one minds.
  ASSERT_TRUE(Until([&] { return session->off(); }));
  EXPECT_EQ(session->Status(), "Faulty crashed");
  EXPECT_EQ(Trouble(1), 1);
  session->Select(2);
  EXPECT_FALSE(session->off());
  EXPECT_TRUE(Playing());
  EXPECT_EQ(session->Status(), "");
  EXPECT_EQ(Trouble(2), std::nullopt);
}

TEST_F(SessionTest, AChoiceIsForTheTrackThatWasChosenThen) {
  Begin();
  AddATrack();
  session->SetInstrument(example);  // For 2, once it has handed over its settings.
  EXPECT_TRUE(session->waits());
  session->Select(1);
  session->SetInstrument(example);  // Another, not in place of that.
  session->Select(2);
  session->SetInstrument(example);  // Nor is this in place of the last.
  ASSERT_TRUE(Until([&] {
    const auto& tracks = session->song().tracks;
    return tracks[0].instrument->name == "Example" && tracks[1].instrument->name == "Example";
  }));
  EXPECT_EQ(session->track(), 2);
}

TEST_F(SessionTest, NamesThePluginThatIsSlowOnAnotherTrack) {
  Begin();
  AddATrack();
  Switch(example);
  ASSERT_TRUE(Playing());
  session->Select(1);
  Press(Fault::kSlowWhenAsked);
  EXPECT_FALSE(Until([] { return false; }, 1));
  session->DeleteTrack();
  session->Select(2);
  session->Tick();
  EXPECT_EQ(session->Status(), "Waiting for Faulty");
  ASSERT_TRUE(Until([&] { return session->song().tracks.size() == 1; }));
  EXPECT_EQ(session->Status(), "");
}

TEST_F(SessionTest, AnotherSongStartsOnItsFirstTrackAndSaysSoBefore) {
  session->AddTrack();
  juce::String before;
  session->on_leave = [&] { before = session->song().tracks.at(1).name; };
  session->New();
  EXPECT_EQ(before, "Track 2");
  EXPECT_EQ(session->track(), 1);
}

TEST_F(SessionTest, TheMetronomeClicksAndIsNoPartOfTheSong) {
  session->SetInstalled({faulty});
  session->SetInstrument(faulty);
  ASSERT_TRUE(Playing());
  ASSERT_TRUE(Until([&] { return !Settings().isEmpty(); }));
  ASSERT_TRUE(Save(song).wasOk());
  const auto before = session->song();
  session->engine().PlaySong(0);
  EXPECT_TRUE(FallsSilent());
  session->SetMetronome(true);
  EXPECT_TRUE(session->metronome());
  EXPECT_TRUE(Sounds());
  EXPECT_EQ(session->song(), before);
  EXPECT_FALSE(session->changed());
  session->Edit("slower", [](auto& song) { song.tempo = {{0, 100}}; });
  EXPECT_TRUE(session->metronome());
  session->engine().TakePeak();
  EXPECT_TRUE(Sounds());  // An edit leaves it on.
}

TEST_F(SessionTest, ATrackIsAsLoudAsTheSongSays) {
  Begin();
  Hold();
  const auto volume = [&](double decibels) {
    session->Edit("volume", [=](auto& song) { song.tracks[0].mix.volume = decibels; });
  };
  volume(-20.0);
  EXPECT_TRUE(Hears(0.025f));
  session->TryMix(1, {.volume = -40.0});
  EXPECT_TRUE(Hears(0.0025f));
  EXPECT_EQ(session->song().tracks[0].mix.volume, -20.0);
  volume(-40.0);
  session->StopTrying();
  EXPECT_TRUE(Hears(0.0025f));
  session->Undo();
  EXPECT_TRUE(Hears(0.025f));
  volume(engine::Mix::kLoudest);
  ASSERT_TRUE(Save(song).wasOk());
  session->TryMix(1, {.volume = -40.0});  // Which ends with the song.
  EXPECT_TRUE(Hears(0.0025f));
  session->New();
  ASSERT_TRUE(session->Open(song).wasOk());
  ASSERT_TRUE(Playing());
  Hold();
  EXPECT_TRUE(Hears(0.498816f));
}

TEST_F(SessionTest, TheMixIsAsLoudAsTheSongSays) {
  Begin();
  Hold();
  session->Edit("volume", [](auto& song) { song.mix.volume = -20.0; });
  EXPECT_TRUE(Hears(0.025f));
  session->TryMix(engine::kMix, {.volume = -40.0});
  EXPECT_TRUE(Hears(0.0025f));
  session->AddTrack();  // Which stops nobody trying.
  EXPECT_TRUE(Hears(0.0025f));
  session->StopTrying();
  EXPECT_TRUE(Hears(0.025f));
  session->Edit("a curve", [](auto& song) { song.curves.volume = {{0, 0.0f}}; });
  EXPECT_TRUE(Hears(0.25f));
  session->Undo();
  EXPECT_TRUE(Hears(0.025f));
}

TEST_F(SessionTest, ASendIsAsLoudAsItsCurveSays) {
  Begin();
  Hold();
  const int track = session->track();
  session->AddBus();
  const int bus = session->track();
  session->Edit("a send", [&](auto& song) {
    auto& from = *project::Find(song, track);
    from.out = 0;
    from.sends = {{bus, -60.0, {{0, 0.0f}}}};
  });
  EXPECT_TRUE(Hears(0.5f));
  session->Edit("quieter",
                [&](auto& song) { project::Find(song, track)->sends[0].curve = {{0, -20.0f}}; });
  EXPECT_TRUE(Hears(0.275f));
}

TEST_F(SessionTest, SaysWhichKnobThePlayerTouched) {
  Begin();
  Hold();
  std::vector<std::pair<int, std::string>> touched;
  session->on_touched = [&](int plugin, const std::string& parameter) {
    touched.emplace_back(plugin, parameter);
  };
  const auto level = session->engine().tracks().at(1).parameters.at(0).id;
  // Neither what a preset does nor a meter is the player's.
  Press(engine::testing::kChangesProgram);
  Hold();
  ASSERT_TRUE(Hears(0.75f));
  CatchUp();
  Press(engine::testing::kTurnsUp);
  ASSERT_TRUE(Until([&] { return !touched.empty(); }));
  EXPECT_EQ(touched, (std::vector{std::pair(1, level)}));
}

// A volume holds while the song stands still, and a knob only follows as it plays.
TEST_F(SessionTest, CurvesAreHeardAndTakenBack) {
  BeginAt(0.6f);
  const auto parameter = session->engine().tracks().at(5).parameters.at(0).id;
  session->AddEffect(5, effect);
  session->AddEffect(engine::kMix, effect);
  const int own = session->song().tracks[0].effects[0].id, all = session->song().effects[0].id;
  ASSERT_TRUE(Loaded(own) && Loaded(all));
  const auto of_effect = session->engine().tracks().at(own).parameters.at(0).id;
  session->Edit("curves", [&](auto& song) {
    song.tracks[0].curves.volume = {{0, -20.0f}};
    song.tracks[0].instrument->curves = {{parameter, {{0, 0.8f}}}};
    song.tracks[0].effects[0].plugin.curves = {{of_effect, {{0, 0.25f}}}};
    song.effects[0].plugin.curves = {{of_effect, {{0, 0.75f}}}};
  });
  EXPECT_TRUE(Hears(0.6f * 0.5f * 0.1f * 0.5f));
  session->engine().PlaySong(0);
  EXPECT_TRUE(Hears(0.8f * 0.25f * 0.1f * 0.75f));
  session->Undo();
  EXPECT_TRUE(Hears(0.8f * 0.25f * 0.75f));  // The knobs stay where they were turned to.
}

// One that moves others has the notes and the keys of those that it follows.
TEST_F(SessionTest, ATrackMovesAnotherInTimeWithIt) {
  BeginAt(0.6f);
  session->Edit("another", [&](auto& song) {
    song.tracks.push_back({"Sweep", project::Describe(faulty), 2});
  });
  ASSERT_TRUE(Playing());
  session->SetMover(true);
  session->Follow(5, true);
  session->Edit("moving", [](auto& song) {
    project::SetSignal(song.tracks[0].curves, {2, 0, engine::Signal::To::kVolume, {}, -20.0f / 66});
  });
  session->Select(5);
  // As a key would be there before an edit that has something to fade out.
  CatchUp();
  Hold();
  // A quarter of the way, as that is its level.
  EXPECT_TRUE(Hears(0.6f * juce::Decibels::decibelsToGain(-5.0f)));
  EXPECT_TRUE(session->Status().isEmpty()) << session->Status();
  session->Undo();
  EXPECT_TRUE(Hears(0.6f));
}

TEST_F(SessionTest, ATrackMovesEffectsByTheNamesOfItsOutputs) {
  BeginAt(0.6f);
  session->AddEffect(5, effect);
  session->AddEffect(engine::kMix, effect);
  session->Edit("another", [&](auto& song) {
    song.tracks.push_back({"Sweep", project::Describe(faulty), 2});
  });
  const int own = session->song().tracks[0].effects[0].id, last = session->song().effects[0].id;
  ASSERT_TRUE(Until(
      [&] { return session->playing(2) && session->playing(own) && session->playing(last); }));
  session->SetMover(true);
  session->Select(5);
  const auto level = [&](int id) {
    return Target{Target::Kind::kParameter, id,
                  session->engine().tracks().at(id).parameters.at(0).id};
  };
  const auto menu = MovedByMenu(*session, 5, level(own));
  ASSERT_EQ(menu.getNumItems(), 2);
  juce::StringArray names;
  for (juce::PopupMenu::MenuItemIterator each(menu); each.next();) names.add(each.getItem().text);
  EXPECT_EQ(names.joinIntoString(", "), "Sweep Left, Sweep Right");
  CatchUp();
  Hold();
  EXPECT_TRUE(Hears(0.6f * 0.5f * 0.5f));
  SetMovedBy(*session, 5, level(own), 2, 1, 1.0f);
  CatchUp();
  EXPECT_EQ(MovedBy(*session, 5, level(own)), "Sweep Right +100%");
  session->Select(2);
  Hold();
  // It plays a quarter, which is what is added to a half.
  EXPECT_TRUE(Hears(0.6f * 0.75f * 0.5f));
  SetMovedBy(*session, engine::kMix, level(last), 2, 0, 1.0f);
  EXPECT_TRUE(Hears(0.6f * 0.75f * 0.75f));
}

// It may have been one when it was chosen.
TEST_F(SessionTest, WhatIsHeardMovesNothing) {
  BeginAt(0.6f);
  session->Edit("another", [&](auto& song) {
    song.tracks.push_back({"Sweep", project::Describe(faulty), 2});
  });
  ASSERT_TRUE(Playing());
  SetMovedBy(*session, 5, {}, 2, 0, 0.5f);
  SetMovedBy(*session, 5,
             {Target::Kind::kParameter, 5, session->engine().tracks().at(5).parameters.at(0).id}, 2,
             0, 0.5f);
  CatchUp();
  const auto& bass = session->song().tracks[0];
  EXPECT_TRUE(bass.curves.signals.empty() && bass.instrument->signals.empty());
  EXPECT_TRUE(bass.instrument->curves.empty());
  EXPECT_EQ(session->Status(), "");
}

// Even if it was last heard of while something else moved it.
TEST_F(SessionTest, AKnobStaysWhereItWasAsSomethingBeginsToMoveIt) {
  BeginAt(0.6f);
  session->Edit("another", [&](auto& song) {
    song.tracks.push_back({"Sweep", project::Describe(faulty), 2});
  });
  ASSERT_TRUE(Playing());
  session->SetMover(true);
  CatchUp();
  Hold();
  const Target level{Target::Kind::kParameter, 5,
                     session->engine().tracks().at(5).parameters.at(0).id};
  const auto plugin = [&]() -> auto& { return *session->song().tracks[0].instrument; };
  const auto base = [&] { return plugin().curves.at(level.parameter).at(0).value; };
  SetMovedBy(*session, 5, level, 2, 0, 0.4f);
  ASSERT_TRUE(Until([&] { return !plugin().signals.empty(); }));
  EXPECT_NEAR(base(), 0.6f, 0.001f);
  EXPECT_TRUE(Hears(0.7f));
  CatchUp();
  SetMovedBy(*session, 5, level, 2, 0, 0.0f);
  EXPECT_TRUE(plugin().curves.empty());
  EXPECT_TRUE(Hears(0.6f));
  SetMovedBy(*session, 5, level, 2, 0, 0.2f);
  ASSERT_TRUE(Until([&] { return !plugin().signals.empty(); }));
  EXPECT_NEAR(base(), 0.6f, 0.001f);
}

// The plug-ins hand over where their knobs are first, and much can happen until then.
TEST_F(SessionTest, NothingMovesAKnobThatHasGoneMeanwhile) {
  BeginAt(0.6f);
  const auto add = [&] {
    session->Edit("a song", [&](auto& song) {
      song.tracks = {{"One", project::Describe(faulty), 5},
                     {.name = "Sweep", .instrument = {}, .id = 2, .mover = true}};
    });
  };
  add();
  const Target level{Target::Kind::kParameter, 5,
                     session->engine().tracks().at(5).parameters.at(0).id};
  SetMovedBy(*session, 5, level, 2, 0, 0.5f);
  session->New();
  add();
  CatchUp();
  EXPECT_TRUE(session->song().tracks[0].instrument->signals.empty());
  session->Select(5);
  ASSERT_TRUE(Playing());
  SetMovedBy(*session, 5, level, 2, 0, 0.5f);
  session->Edit("another",
                [&](auto& song) { song.tracks[0].instrument = project::Describe(example); });
  CatchUp();
  ASSERT_TRUE(Until([&] { return session->instrument()->name == example.name; }));
  CatchUp();
  EXPECT_TRUE(session->song().tracks[0].instrument->signals.empty());
}

TEST_F(SessionTest, AMoverHasTheNotesThatItFollowsAsTheyChange) {
  BeginAt(0.6f);
  session->Edit("another", [&](auto& song) {
    song.tracks.push_back({"Sweep", project::Describe(faulty), 2});
  });
  ASSERT_TRUE(Playing());
  session->SetMover(true);
  session->Follow(5, true);
  session->Edit("moving", [](auto& song) {
    project::SetSignal(song.tracks[0].curves, {2, 0, engine::Signal::To::kVolume, {}, -20.0f / 66});
  });
  session->Edit("a note", [](auto& song) {
    song.tracks[0].clips = {{.id = 30,
                             .name = "",
                             .length = 960000,
                             .notes = std::vector<engine::Note>{{0, 960000, 60}}}};
    song.tracks[0].places = {{30, 0, 960000}};
  });
  session->engine().PlaySong(0);
  EXPECT_TRUE(Hears(0.6f * juce::Decibels::decibelsToGain(-5.0f)));
  session->Select(2);
  session->Follow(5, false);
  EXPECT_TRUE(Hears(0.6f));
  session->Follow(5, true);
  session->engine().PlaySong(0);
  EXPECT_TRUE(Hears(0.6f * juce::Decibels::decibelsToGain(-5.0f)));
}

TEST_F(SessionTest, AMoverHasNoTroubleOnTheWayToTheMix) {
  BeginAt(0.6f);
  session->Edit("one that isn't here",
                [](auto& song) { song.effects = {{40, {"VST3", "Gone", "Nobody", 1, {}}}}; });
  EXPECT_TRUE(session->Status().contains("Gone")) << session->Status();
  session->SetMover(true);
  EXPECT_EQ(session->Status(), "");
}

TEST_F(SessionTest, SoloIsNotForThoseThatMoveOthers) {
  session->Edit("two", [](auto& song) {
    song.tracks = {{.name = "Bass", .instrument = {}, .id = 1},
                   {.name = "Sweep", .instrument = {}, .id = 2, .mover = true},
                   {.name = "Lead", .instrument = {}, .id = 3}};
  });
  session->Solo(3, true);
  EXPECT_TRUE(session->heard(2));  // In what it moves.
  EXPECT_FALSE(session->heard(1));
  session->Solo(3, false);
  session->Solo(2, true);
  EXPECT_TRUE(session->heard(1));
}

TEST_F(SessionTest, AKnobThatACurveTurnedIsNoChange) {
  BeginAt(0.6f);
  const auto parameter = session->engine().tracks().at(5).parameters.at(0).id;
  session->Edit("curves", [&](auto& song) {
    song.tracks[0].instrument->curves = {{parameter, {{0, 0.8f}}}};
  });
  ASSERT_TRUE(Save(song).wasOk());
  ASSERT_FALSE(session->changed());
  const auto before = Settings();
  session->engine().PlaySong(0);
  Hold();
  ASSERT_TRUE(Hears(0.8f));
  bool fetched = false;
  session->Fetch([&] { fetched = true; });
  ASSERT_TRUE(Until([&] { return fetched; }));
  EXPECT_NE(Settings(), before);  // They are kept, in case it was the player after all.
  EXPECT_FALSE(session->changed());
  session->engine().StopSong();
  Turn();  // The player does, and the plug-in says so.
  EXPECT_TRUE(session->changed());
}

TEST_F(SessionTest, AQuietKnobIsAChangeIfNoCurveHasMovedThePlugin) {
  BeginAt(0.6f);
  const auto parameter = session->engine().tracks().at(5).parameters.at(0).id;
  session->Edit("curves", [&](auto& song) {
    song.tracks[0].instrument->curves = {{parameter, {{0, 0.8f}}}};
  });
  ASSERT_TRUE(Save(song).wasOk());
  Press(Fault::kTurnsQuietly);  // The song never played.
  EXPECT_TRUE(Until([&] {
    session->Fetch([] {});
    return session->changed();
  }));
}

// The curve leaves the plug-in as it was, so its settings only change with the turn.
TEST_F(SessionTest, ATurnThatThePluginSaysTooEarlyIsAChangeWithACurveToo) {
  BeginAt(0.6f);
  const auto parameter = session->engine().tracks().at(5).parameters.at(0).id;
  session->Edit("curves", [&](auto& song) {
    song.tracks[0].instrument->curves = {{parameter, {{0, 0.75f}, {960, 0.75f}, {960, 0.6f}}}};
  });
  ASSERT_TRUE(Save(song).wasOk());
  session->engine().PlaySong(0);
  Hold();
  ASSERT_TRUE(Hears(0.75f));
  ASSERT_TRUE(Hears(0.6f));
  session->engine().StopSong();
  Press(Fault::kTurnsUpLate);
  EXPECT_TRUE(Until([&] { return session->changed(); }));
}

TEST_F(SessionTest, AMeterThatMovesWithACurveIsNoChange) {
  BeginAt(0.6f);
  const auto parameter = session->engine().tracks().at(5).parameters.at(0).id;
  session->Edit("curves", [&](auto& song) {
    song.tracks[0].instrument->curves = {{parameter, {{0, 0.8f}}}};
  });
  Press(Fault::kMeters);
  ASSERT_TRUE(Save(song).wasOk());
  const auto before = Settings();
  session->engine().PlaySong(0);
  ASSERT_TRUE(Until([&] {
    session->Fetch([] {});
    return Settings() != before;
  }));
  EXPECT_FALSE(session->changed());
}

TEST_F(SessionTest, AnotherInstrumentHasNoneOfTheLastOnesCurves) {
  Begin();
  session->Edit("curves", [&](auto& song) {
    song.tracks[0].curves.volume = {{0, -20.0f}};
    song.tracks[0].instrument->curves = {{"1", {{0, 0.8f}}}};
  });
  const auto before = project::CurvesOf(session->song().tracks[0]);
  Switch(example);
  EXPECT_EQ(project::CurvesOf(session->song().tracks[0]),
            (engine::Curves{.volume = before.volume}));
  ASSERT_TRUE(Playing());
  session->Undo();
  ASSERT_TRUE(Until([&] { return session->instrument()->name == faulty.name; }));
  EXPECT_EQ(project::CurvesOf(session->song().tracks[0]), before);
}

// As each note does that is recorded meanwhile.
TEST_F(SessionTest, ADragIsHeardWhateverElseChanges) {
  Begin();
  AddATrack();
  session->Select(1);
  Hold();
  EXPECT_TRUE(Hears(0.25f));
  session->TryMix(1, {.volume = -20.0});
  EXPECT_TRUE(Hears(0.025f));
  session->Edit("slower", [](auto& song) { song.tempo = {{0, 100}}; });
  session->Solo(1, true);
  EXPECT_FALSE(Until([&] { return session->engine().TakePeak() > 0.03f; }, 1));
  session->StopTrying();
  EXPECT_TRUE(Hears(0.25f));
}

TEST_F(SessionTest, ASendIsHeardWhileItIsDragged) {
  Begin();
  Hold();
  session->AddBus();
  const int bus = session->track();
  EXPECT_TRUE(Hears(0.25f));
  const auto before = session->song();
  session->TrySend(1, bus, 0.0);  // Before there is one.
  EXPECT_TRUE(Hears(0.5f));
  EXPECT_EQ(session->song(), before);
  session->Edit("slower", [](auto& song) { song.tempo = {{0, 100}}; });
  session->TrySend(1, bus, -20.0);
  EXPECT_TRUE(Hears(0.275f));
  session->SetSend(1, bus, 0.0);
  CatchUp();
  (void)session->engine().TakePeak();
  EXPECT_TRUE(Hears(0.275f));
  session->StopTrying();
  EXPECT_TRUE(Hears(0.5f));
  session->TrySend(1, bus, engine::Mix::kQuietest);
  EXPECT_TRUE(Hears(0.25f));
  session->StopTrying();
  EXPECT_TRUE(Hears(0.5f));
}

// Or it would hear itself.
TEST_F(SessionTest, NothingIsSentWhereItCannotGoWhileItIsDragged) {
  Begin();
  Hold();
  session->AddBus();
  const int bus = session->track();
  session->SetOut(1, bus);
  EXPECT_TRUE(Hears(0.25f));
  // All of it goes there already, and a bus can't hear itself.
  for (const auto& [track, to] : {std::pair{1, bus}, {bus, bus}, {bus, 99}, {99, bus}}) {
    session->TrySend(track, to, 0.0);
    CatchUp();
    EXPECT_FALSE(Until([&] { return session->engine().TakePeak() > 0.26f; }, 1)) << track;
    EXPECT_TRUE(Hears(0.25f)) << track;
  }
}

// Nothing else of its track can be heard, so it would be silent until the mouse is up.
TEST_F(SessionTest, ASendToASoloedBusIsHeardWhileItIsDragged) {
  Begin();
  Hold();
  EXPECT_TRUE(Hears(0.25f));
  session->AddBus();
  const int bus = session->track();
  session->Solo(bus, true);
  EXPECT_TRUE(FallsSilent());
  session->TrySend(1, bus, 0.0);
  EXPECT_TRUE(Hears(0.25f));
  session->StopTrying();
  EXPECT_TRUE(FallsSilent());
}

TEST_F(SessionTest, ADraggedSendEndsWithItsBus) {
  Begin();
  Hold();
  session->AddBus();
  session->TrySend(1, session->track(), 0.0);
  EXPECT_TRUE(Hears(0.5f));
  session->DeleteTrack();
  EXPECT_TRUE(Hears(0.25f));
  session->Undo();
  CatchUp();
  EXPECT_FALSE(Until([&] { return session->engine().TakePeak() > 0.26f; }, 1));
}

TEST_F(SessionTest, ADraggedSendEndsWithItsSong) {
  Begin();
  session->AddBus();
  const int bus = session->track();
  ASSERT_TRUE(Save(song).wasOk());
  session->TrySend(1, bus, 0.0);
  ASSERT_TRUE(session->Open(song).wasOk());
  session->Select(1);
  ASSERT_TRUE(Playing());
  Hold();
  EXPECT_TRUE(Hears(0.25f));
}

// By a key, with the mouse still down.
TEST_F(SessionTest, ADragEndsWithItsTrack) {
  Begin();
  session->TryMix(1, {.volume = -20.0});
  session->DeleteTrack();
  ASSERT_TRUE(Until([&] { return session->song().tracks.empty(); }));
  session->Undo();
  ASSERT_TRUE(Playing());
  Hold();
  EXPECT_TRUE(Hears(0.25f));
}

TEST_F(SessionTest, AMutedTrackIsSilentAndComesBackInTheMiddleOfItsNote) {
  Begin();
  Hold();
  EXPECT_TRUE(Hears(0.25f));
  session->Edit("muting", [](auto& song) { song.tracks[0].mix.mute = true; });
  EXPECT_TRUE(FallsSilent());
  session->Undo();
  EXPECT_TRUE(Hears(0.25f));
}

TEST_F(SessionTest, SaysWhyTheChosenTrackCannotBeHeard) {
  Begin();
  AddATrack();
  session->Edit("naming", [](auto& song) { song.tracks[0].name = "Bass"; });
  EXPECT_EQ(session->Status(), "");
  session->Solo(1, true);
  EXPECT_EQ(session->Status(), "Track 2 is silent: another track is soloed");
  session->Select(1);
  EXPECT_EQ(session->Status(), "");
  session->Edit("muting", [](auto& song) { song.tracks[0].mix.mute = true; });
  EXPECT_EQ(session->Status(), "Bass is muted");
}

TEST_F(SessionTest, OnlyWhatIsSoloedIsHeardAndThatIsNoPartOfTheSong) {
  Begin();
  AddATrack();
  const auto before = session->song();
  EXPECT_TRUE(session->heard(1) && session->heard(2));
  session->Solo(2, true);
  EXPECT_TRUE(session->soloed(2) && session->heard(2));
  EXPECT_FALSE(session->soloed(1) || session->heard(1));
  session->Select(1);
  Hold();
  EXPECT_TRUE(FallsSilent());
  session->Solo(1, true);  // Both are.
  EXPECT_TRUE(Hears(0.25f));
  session->TryMix(1, {.volume = -20.0});
  EXPECT_TRUE(Hears(0.025f));
  session->StopTrying();
  session->Solo(1, false);
  session->TryMix(1, {.volume = -20.0});  // Which it isn't heard by.
  EXPECT_TRUE(FallsSilent());
  session->StopTrying();
  EXPECT_EQ(session->song(), before);
  EXPECT_EQ(session->undoes(), "Add Track");
  session->Select(2);
  session->DeleteTrack();  // The only one that is.
  EXPECT_TRUE(Until([&] { return session->heard(1); }));
  EXPECT_TRUE(Hears(0.25f));
  session->Undo();
  EXPECT_FALSE(session->heard(1));
  session->Edit("muting", [](auto& song) { song.tracks[1].mix.mute = true; });
  EXPECT_FALSE(session->heard(2));
  session->New();
  EXPECT_FALSE(session->soloed(2));  // Which is another track now.
}

TEST_F(SessionTest, ABusHasWhatIsSentToItAndIsMixedAsATrackIs) {
  session->SetInstalled({faulty, effect});
  session->SetInstrument(faulty);
  ASSERT_TRUE(Playing());
  session->AddBus(Session::Feed::kOut);
  const int bus = session->track();
  EXPECT_FALSE(project::Find(session->song(), bus)->instrument);
  EXPECT_EQ(session->Status(), "");
  session->AddEffect(bus, effect);
  ASSERT_TRUE(Loaded(Chain(bus).at(0)));
  session->Select(1);
  Hold();
  EXPECT_TRUE(Hears(0.125f));
  session->TryMix(bus, {.volume = -20.0});
  EXPECT_TRUE(Hears(0.0125f));
  session->StopTrying();
  session->SetOut(session->track(), 0);
  EXPECT_TRUE(Hears(0.25f));
  session->SetSend(session->track(), bus, -20.0);
  EXPECT_TRUE(Hears(0.2625f));
  session->SetSend(session->track(), bus, engine::Mix::kQuietest);
  EXPECT_TRUE(Hears(0.25f));
  session->Select(bus);
  session->SetInstrument(faulty);  // It has no use for one.
  EXPECT_EQ(session->Status(), "");
  EXPECT_FALSE(project::Find(session->song(), bus)->instrument);
  EXPECT_EQ(session->undoes(), "Change Send");
}

TEST_F(SessionTest, NoTwoHaveTheSameName) {
  const auto names = [&] {
    juce::StringArray all;
    for (const auto& track : session->song().tracks) all.add(track.name);
    return all.joinIntoString(", ");
  };
  session->AddBus();
  session->AddTrack();
  session->AddBus();
  EXPECT_EQ(names(), "Track 1, Bus 1, Track 2, Bus 2");
  session->Select(session->song().tracks[1].id);
  session->DeleteTrack();
  session->AddBus();
  EXPECT_EQ(names(), "Track 1, Track 2, Bus 2, Bus 1");
}

TEST_F(SessionTest, ASidechainHearsATrackThatIsMutedOrNotSoloed) {
  Begin();
  AddATrack();
  session->SetInstalled({faulty, example, effect});
  session->AddEffect(2, effect);
  const int id = Chain(2).at(0);
  ASSERT_TRUE(Loaded(id));
  session->Solo(2, true);
  Hold();
  session->Select(1);
  Hold();
  EXPECT_TRUE(Hears(0.125f));
  session->SetHears(id, 1);
  EXPECT_EQ(session->undoes(), "Change " + effect.name + " Sidechain");
  EXPECT_TRUE(FallsSilent());  // As it takes away the same.
  session->Edit("muting", [](auto& song) { song.tracks[0].mix.mute = true; });
  EXPECT_TRUE(FallsSilent());
  session->SetHears(id, 0);
  EXPECT_TRUE(Hears(0.125f));
}

TEST_F(SessionTest, ASidechainHearsABusWhateverIsSoloed) {
  Begin();
  AddATrack();
  session->SetInstalled({faulty, example, effect});
  session->Edit("a bus", [](auto& song) {
    song.tracks.push_back({.name = "Drums", .instrument = {}, .id = 3, .bus = true});
    song.tracks[0].out = 3;
  });
  session->AddEffect(2, effect);
  const int id = Chain(2).at(0);
  ASSERT_TRUE(Loaded(id));
  session->SetHears(id, 3);
  session->Solo(2, true);
  session->Select(1);
  Hold();
  EXPECT_TRUE(Hears(0.125f));  // What the effect takes away from nothing, halved.
  EXPECT_FALSE(session->heard(1) || session->heard(3));
  EXPECT_EQ(session->Status(), "Track 1 is silent: another track is soloed");
  session->Select(2);
  Hold();
  EXPECT_TRUE(FallsSilent());  // As it takes away the same.
  session->RemoveEffect(id);
  EXPECT_TRUE(Hears(0.25f));
  session->AddEffect(engine::kMix, effect);
  const int mix = Chain(engine::kMix).at(0);
  ASSERT_TRUE(Loaded(mix));
  session->SetHears(mix, 3);
  EXPECT_TRUE(FallsSilent());
  session->SetHears(mix, 0);
  EXPECT_TRUE(Hears(0.125f));
  // With something else soloed that goes to the bus, the bus is heard, so nothing more gets in.
  session->SetHears(mix, 3);
  session->Edit("a silent track", [](auto& song) {
    song.tracks.push_back({.name = "Snare", .instrument = {}, .id = 4, .out = 3});
  });
  session->Solo(2, false);
  session->Solo(4, true);
  session->TurnEffect(mix, false);
  EXPECT_TRUE(FallsSilent());
}

// The effect halves, and all that the bus gets is what is sent.
TEST_F(SessionTest, ABusThatIsDeletedIsNotHeardWithoutItsEffects) {
  session->SetInstalled({faulty, effect});
  session->SetInstrument(faulty);
  ASSERT_TRUE(Playing());
  session->AddBus(Session::Feed::kOut);
  session->Edit("muting", [](auto& song) { song.tracks[1].mix.mute = true; });
  session->Select(1);
  session->AddBus(Session::Feed::kSend);
  const int bus = session->track();
  session->Select(1);
  session->SetSend(session->track(), bus, 0.0);
  session->AddEffect(bus, effect);
  ASSERT_TRUE(Loaded(Chain(bus).at(0)));
  Hold();
  ASSERT_TRUE(Hears(0.125f));
  session->Select(bus);
  session->engine().TakePeak();
  session->DeleteTrack();
  EXPECT_FALSE(Until([&] { return session->engine().TakePeak() > 0.13f; }, 1));
}

TEST_F(SessionTest, ABusThatGoesMeanwhileGetsNothing) {
  Begin();
  AddATrack();
  session->AddBus();
  const int bus = session->track();
  session->SetInstalled({faulty, example, effect});
  session->AddEffect(2, effect);
  const int id = Chain(2).at(0);
  ASSERT_TRUE(Loaded(id));
  session->Select(1);
  Press(Fault::kSlowWhenAsked);
  session->Edit("deleting", [bus](auto& song) {
    project::Remove(song, bus);
    project::Remove(song, 1);
  });
  session->Select(2);
  session->SetOut(session->track(), bus);
  session->SetSend(session->track(), bus, 0.0);
  session->SetHears(id, bus);
  ASSERT_NE(project::Find(session->song(), bus), nullptr);  // It waits.
  ASSERT_TRUE(Until([&] { return session->song().tracks.size() == 1; }));
  EXPECT_EQ(session->Status(), "");
  EXPECT_EQ(session->undoes(), "deleting");
}

// Two ways on from each of 40, which is a trillion to the mix.
TEST_F(SessionTest, KnowsWhatIsHeardHoweverManyWaysThereAre) {
  session->Edit("buses", [](auto& song) {
    for (int id = 100; id < 180; ++id) {
      const int next = (id / 2 + 1) * 2;
      song.tracks.push_back({.name = "Bus", .instrument = {}, .id = id, .bus = true});
      if (next >= 180) {
        song.tracks.back().mix.mute = true;
        continue;
      }
      song.tracks.back().out = next;
      song.tracks.back().sends = {{next + 1, 0.0}};
    }
  });
  ASSERT_EQ(session->song().tracks.size(), 81u);
  EXPECT_FALSE(session->heard(100));
}

// Song: 1 goes to the bus 3 and sends to the bus 4, and 2 goes to 3.
TEST_F(SessionTest, SoloingIsAboutTheWaysToTheMix) {
  Begin();
  AddATrack();
  session->Edit("buses", [](auto& song) {
    song.tracks.push_back({.name = "Group", .instrument = {}, .id = 3, .bus = true});
    song.tracks.push_back({.name = "Return", .instrument = {}, .id = 4, .bus = true});
    song.tracks[0].out = song.tracks[1].out = 3;
    song.tracks[0].sends = {{4, 20 * std::log10(0.5)}};
  });
  session->Select(2);
  Hold();
  session->Select(1);
  Hold();
  EXPECT_TRUE(Hears(0.625f));
  const auto heard = [&] {
    std::vector<int> ids;
    for (const int id : {1, 2, 3, 4})
      if (session->heard(id)) ids.push_back(id);
    return ids;
  };
  session->Solo(1, true);  // By both of its ways.
  EXPECT_EQ(heard(), (std::vector{1, 3, 4}));
  EXPECT_TRUE(Hears(0.375f));
  session->Solo(1, false);
  session->Solo(3, true);  // All that goes there, and not what 1 sends elsewhere.
  EXPECT_EQ(heard(), (std::vector{1, 2, 3}));
  EXPECT_TRUE(Hears(0.5f));
  session->Solo(3, false);
  session->Solo(4, true);  // Only what is sent.
  EXPECT_EQ(heard(), (std::vector{1, 4}));
  EXPECT_TRUE(Hears(0.125f));
  session->Select(2);
  EXPECT_EQ(session->Status(), "Track 2 is silent: another track is soloed");
  session->Solo(4, false);
  session->Edit("muting", [](auto& song) { song.tracks[2].mix.mute = true; });
  EXPECT_EQ(heard(), (std::vector{1, 4}));
  EXPECT_EQ(session->Status(), "Track 2 is silent: Group is muted");
  EXPECT_TRUE(Hears(0.125f));
}

// A sampler's settings can be tens of megabytes.
TEST_F(SessionTest, AutosavingNeverHoldsUpTheWindow) {
  Begin();
  std::promise<void> let_go;
  std::atomic<int> times = 0;
  session->keep = [&, held = let_go.get_future().share()](const auto& song, const auto& folder) {
    ++times;
    held.wait();
    return project::Autosave(song, folder);
  };
  session->Autosave();
  session->Edit("another", [](auto& song) { song.tracks[0].name = "Later"; });
  session->Autosave();  // While it is still at the first.
  EXPECT_FALSE(project::HasAutosave(untitled));
  let_go.set_value();
  Keep();
  EXPECT_LE(times, 2);
  Keep();
  EXPECT_EQ(times, 2);
  project::Project kept;
  ASSERT_TRUE(project::OpenAutosave(untitled, kept).wasOk());
  EXPECT_EQ(kept, session->song());
}

TEST_F(SessionTest, WhatIsStillBeingKeptIsGoneOnceItIsLetGo) {
  session->SetInstalled({});
  const auto keep = [&] {
    session->Edit("a large one", [](auto& song) {
      song.tracks[0].instrument =
          project::Plugin{"VST3", "Gone", "Nobody", 1, juce::MemoryBlock(30'000'000, true)};
    });
    session->Autosave();
  };
  const auto kept = [&] {
    session->Settle();
    return project::HasAutosave(untitled);
  };
  keep();
  EXPECT_TRUE(kept());
  session->Discard();
  EXPECT_FALSE(kept());
  session->New();
  keep();
  session->Discard();
  EXPECT_FALSE(kept());
  session->New();
  keep();
  session->New();
  EXPECT_FALSE(kept());
  keep();
  ASSERT_TRUE(Save(song).wasOk());
  EXPECT_FALSE(kept());
}

TEST_F(SessionTest, SaysOnceThatASavedSongHasChanged) {
  Begin();
  ASSERT_TRUE(Save(song).wasOk());
  int changes = 0;
  session->on_change = [&] { ++changes; };
  Turn();
  EXPECT_EQ(changes, 1);
}

TEST_F(SessionTest, AGroupGoesOnAfterItIsDoneAgain) {
  for (int i = 0; i < 2; ++i) session->Edit("Record", Lengthen, 7);
  session->Undo();
  session->Redo();
  session->Edit("Record", Lengthen, 7);
  session->Undo();
  EXPECT_EQ(session->undoes(), "");
}

TEST_F(SessionTest, BlamesNoPluginWhileItWaitsForMoreThanOne) {
  Begin();
  AddATrack();
  session->Select(1);
  Press(Fault::kSlowWhenAsked);
  EXPECT_FALSE(Until([] { return false; }, 1));
  bool done = false;
  session->Fetch([&] { done = true; });
  session->Tick();
  EXPECT_EQ(session->Status(), "Waiting for plug-ins");
  ASSERT_TRUE(Until([&] { return done; }));
}

TEST_F(SessionTest, AnInstrumentForATrackThatIsGoingComesToNothing) {
  Begin();
  session->DeleteTrack();
  EXPECT_TRUE(session->waits());
  session->SetInstrument(example);
  ASSERT_TRUE(Until([&] { return !session->waits(); }));
  EXPECT_TRUE(session->song().tracks.empty());
  EXPECT_EQ(session->undoes(), "Delete Track 1");
}

TEST_F(SessionTest, DeletingTheLastOfThreeLeavesTheOneBeforeIt) {
  session->AddTrack();
  session->AddTrack();
  session->DeleteTrack();
  EXPECT_EQ(session->track(), 2);
}

TEST_F(SessionTest, OffersInstrumentsAndEffectsApart) {
  auto maker = example;  // Of noise, from nothing.
  maker.name = "Maker";
  maker.isInstrument = false;
  maker.numInputChannels = 0;
  maker.fileOrIdentifier = "/maker";
  session->SetInstalled({effect, maker, example});
  ASSERT_EQ(session->Effects().size(), 1);
  EXPECT_EQ(session->Effects()[0].name, effect.name);
  ASSERT_EQ(session->Instruments().size(), 1);
}

TEST_F(SessionTest, AMoverCanHaveAnyPluginAndIsNotTheFavourite) {
  auto maker = example;
  maker.name = "Maker";
  maker.isInstrument = false;
  maker.numInputChannels = 0;
  maker.fileOrIdentifier = "/maker";
  session->SetInstalled({effect, maker, example, faulty});
  const auto others = session->Others();
  ASSERT_EQ(others.size(), 2);
  EXPECT_EQ(std::ranges::count(others, juce::String("Maker"), &juce::PluginDescription::name), 1);
  session->favourite = faulty.createIdentifierString();
  session->SetMover(true);
  session->SetInstrument(maker);
  ASSERT_TRUE(Until([&] { return session->instrument()->name == "Maker"; }));
  session->AddTrack();
  // Nor if it says that it is an instrument.
  session->SetMover(true);
  session->SetInstrument(example);
  ASSERT_TRUE(Until([&] { return session->instrument()->name == example.name; }));
  EXPECT_EQ(session->favourite, faulty.createIdentifierString());
}

// JUCE reads that in place of the plug-in, and it doesn't count the channels.
TEST_F(SessionTest, OffersAnEffectWithAModuleInfo) {
  const auto bundle = home.getChildFile("Fast.vst3");
  const auto info = bundle.getChildFile("Contents/Resources/moduleinfo.json");
  ASSERT_TRUE(info.create().wasOk());
  ASSERT_TRUE(info.replaceWithText(R"({
    "Name": "Fast", "Version": "1.0",
    "Factory Info": {"Vendor": "Nobody", "URL": "", "E-Mail": "", "Flags": {"Unicode": true}},
    "Classes": [{"CID": "ABCDEF019182FAEB4D7563684D756351", "Category": "Audio Module Class",
                 "Name": "Fast", "Vendor": "Nobody", "Version": "1.0", "SDKVersion": "VST 3.7",
                 "Sub Categories": ["Fx"], "Class Flags": 0, "Cardinality": 2147483647,
                 "Snapshots": []}]})"));
  juce::VST3PluginFormatHeadless format;
  juce::OwnedArray<juce::PluginDescription> found;
  format.findAllTypesForFile(found, bundle.getFullPathName());
  ASSERT_EQ(found.size(), 1);
  ASSERT_EQ(found[0]->numInputChannels, 0);
  session->SetInstalled({*found[0]});
  EXPECT_EQ(session->Effects().size(), 1);
}

TEST_F(SessionTest, AnEffectIsHeardAndCanBeBypassedAndRemoved) {
  Begin();
  session->SetInstalled({faulty, example, effect});
  Hold();
  session->AddEffect(1, effect);
  EXPECT_EQ(session->undoes(), "Add " + effect.name);
  EXPECT_TRUE(Hears(0.125f));
  session->AddEffect(engine::kMix, effect);
  EXPECT_TRUE(Hears(0.0625f));
  const int first = Chain(1).at(0), mix = Chain(engine::kMix).at(0);
  session->TurnEffect(first, false);
  EXPECT_EQ(session->undoes(), "Bypass " + effect.name);
  EXPECT_TRUE(Hears(0.125f));
  session->RemoveEffect(mix);
  ASSERT_TRUE(Until([&] { return session->undoes() == "Remove " + effect.name; }));
  EXPECT_TRUE(Hears(0.25f));
  session->TurnEffect(first, true);
  EXPECT_EQ(session->undoes(), "Enable " + effect.name);
  EXPECT_TRUE(Hears(0.125f));
  session->Undo();
  session->Undo();
  EXPECT_EQ(Chain(engine::kMix), std::vector{mix});
  ASSERT_TRUE(Loaded(mix));
  EXPECT_TRUE(Hears(0.125f));
  EXPECT_EQ(session->Status(), "");
}

TEST_F(SessionTest, AnEffectMovesAsFarAsThereIsRoom) {
  session->SetInstalled({example, effect});
  for (int i = 0; i < 3; ++i) session->AddEffect(1, effect);
  const auto all = Chain(1);
  ASSERT_EQ(all.size(), 3u);
  session->MoveEffect(all[0], 1);
  EXPECT_EQ(session->undoes(), "Move " + effect.name);
  EXPECT_EQ(Chain(1), (std::vector{all[1], all[0], all[2]}));
  session->MoveEffect(all[2], -5);
  EXPECT_EQ(Chain(1), (std::vector{all[2], all[1], all[0]}));
  session->Undo();
  session->MoveEffect(all[2], 1);  // It is the last.
  session->MoveEffect(77, 1);
  session->RemoveEffect(77);
  session->TurnEffect(77, false);
  session->AddEffect(77, effect);
  session->AddEffect(0, effect);  // What track() is without one.
  EXPECT_TRUE(session->song().effects.empty());
  EXPECT_EQ(Chain(1), (std::vector{all[1], all[0], all[2]}));
  EXPECT_FALSE(session->redoes().isEmpty());  // None of those was an edit.
}

// Neither can stand the sound, so the first to hear it is the one that crashes.
TEST_F(SessionTest, AMoveIsHeardAndLoadsNothingAgain) {
  BeginLoud();
  session->Play(juce::MidiMessage::noteOff(1, 60));
  ASSERT_TRUE(FallsSilent());
  session->AddEffect(5, effect);
  session->AddEffect(5, effect);
  const auto all = Chain(5);
  ASSERT_TRUE(Loaded(all[0]) && Loaded(all[1]));
  session->MoveEffect(all[1], -1);
  EXPECT_TRUE(session->playing(all[0]) && session->playing(all[1]));
  EXPECT_TRUE(FallsSilent());  // Which gives it time, as a key waits for no fade.
  Hold();
  ASSERT_TRUE(Until([&] { return session->off(); }));
  EXPECT_EQ(Trouble(5), all[1]);
}

TEST_F(SessionTest, AnEffectComesBackWithItsSound) {
  Begin();
  session->SetInstalled({faulty, example, effect});
  Hold();
  const auto quiet = Saved(effect, 0.25f);
  session->Edit("adding", [&](auto& song) {
    project::Effect one{.id = 20, .plugin = project::Describe(effect)};
    one.plugin.settings = quiet;
    song.tracks[0].effects.push_back(one);
  });
  EXPECT_TRUE(Hears(0.0625f));
  ASSERT_TRUE(Loaded(20));
  session->RemoveEffect(20);
  EXPECT_TRUE(Hears(0.25f));
  session->Undo();
  EXPECT_TRUE(Hears(0.0625f));
  EXPECT_EQ(*session->song().tracks[0].effects.at(0).plugin.settings, quiet);
  ASSERT_TRUE(Loaded(20));
  session->DeleteTrack();
  ASSERT_TRUE(Until([&] { return session->song().tracks.empty(); }));
  EXPECT_TRUE(session->engine().tracks().empty());
  session->Undo();
  ASSERT_TRUE(Playing() && Loaded(20));
  Hold();
  EXPECT_TRUE(Hears(0.0625f));
  EXPECT_GT(session->NewId(), 20);
}

TEST_F(SessionTest, AnotherInstrumentGoesThroughTheSameEffects) {
  Begin();
  session->SetInstalled({faulty, example, effect});
  session->AddEffect(1, effect);
  const int id = Chain(1).at(0);
  ASSERT_TRUE(Loaded(id));
  Switch(example);
  ASSERT_TRUE(Playing());
  Switch(faulty);
  ASSERT_TRUE(Playing());
  Hold();
  EXPECT_TRUE(Hears(0.125f));
}

TEST_F(SessionTest, EffectsAreSavedWithTheSongAndNotInTheNext) {
  Begin();
  session->SetInstalled({faulty, example, effect});
  session->SetInstrument(faulty);
  session->AddEffect(1, effect);
  session->AddEffect(engine::kMix, effect);
  ASSERT_TRUE(Loaded(Chain(1).at(0)) && Loaded(Chain(engine::kMix).at(0)));
  ASSERT_TRUE(Save(song).wasOk());
  const auto saved = session->song();
  EXPECT_FALSE(saved.tracks[0].effects[0].plugin.settings->isEmpty());
  EXPECT_FALSE(saved.effects[0].plugin.settings->isEmpty());
  session->New();
  session->SetInstrument(faulty);
  ASSERT_TRUE(Playing());
  Hold();
  EXPECT_TRUE(Hears(0.25f));
  ASSERT_TRUE(session->Open(song).wasOk());
  EXPECT_EQ(session->song(), saved);
  ASSERT_TRUE(Playing());
  Hold();
  EXPECT_TRUE(Hears(0.0625f));
}

TEST_F(SessionTest, ATrackIsSilentWhileACrashedEffectCannotBeLoadedAgain) {
  BeginLoud();
  const auto folder = home.getChildFile("plug-ins");
  auto moved = effect;
  const juce::File original(effect.fileOrIdentifier);
  moved.fileOrIdentifier = folder.getChildFile(original.getFileName()).getFullPathName();
  ASSERT_TRUE(original.copyDirectoryTo(juce::File(moved.fileOrIdentifier)));
  session->SetInstalled({faulty, example, moved});
  session->AddEffect(5, moved);
  ASSERT_TRUE(Until([&] { return session->off(); }));
  ASSERT_EQ(session->Status(), effect.name + " crashed. Track 1 is silent");
  ASSERT_TRUE(folder.deleteRecursively());
  session->TurnOn();
  ASSERT_TRUE(Until([&] { return session->off(); }));
  EXPECT_TRUE(session->Status().startsWith(effect.name + " failed to load: ")) << session->Status();
  EXPECT_TRUE(session->Status().endsWith(". Track 1 is silent")) << session->Status();
}

// It could be there to keep a track from being too loud.
TEST_F(SessionTest, ATrackIsSilentWhileAnEffectOnItHasCrashed) {
  BeginLoud();
  const auto& name = effect.name;
  session->AddEffect(5, effect);
  const int id = Chain(5).at(0);
  EXPECT_EQ(session->Status(), "Loading " + name);
  ASSERT_TRUE(Until([&] { return session->off(); }));
  const auto said = name + " crashed. Track 1 is silent";
  EXPECT_EQ(session->Status(), said);
  EXPECT_EQ(Trouble(5), id);
  EXPECT_EQ(session->TroubleWith(id), said);
  ASSERT_TRUE(Playing());
  Hold();
  EXPECT_TRUE(FallsSilent());
  session->TurnEffect(id, false);
  EXPECT_FALSE(session->off());
  EXPECT_EQ(session->Status(), "");
  EXPECT_TRUE(Hears(0.95f));
  session->Undo();
  EXPECT_EQ(session->Status(), said);
  session->Play(juce::MidiMessage::noteOff(1, 60));
  session->TurnOn();
  EXPECT_FALSE(session->off());
  ASSERT_TRUE(Loaded(id));
  EXPECT_EQ(session->Status(), "");
}

TEST_F(SessionTest, SoloGoesThroughABusIntoAnother) {
  session->Edit("buses", [](auto& song) {
    song.tracks[0].out = 2;
    song.tracks.push_back({.name = "In", .instrument = {}, .id = 2, .bus = true, .out = 3});
    song.tracks.push_back({.name = "Out", .instrument = {}, .id = 3, .bus = true});
    song.tracks.push_back({.name = "Other", .instrument = {}, .id = 4, .out = 3});
  });
  session->Solo(1, true);
  EXPECT_TRUE(session->heard(1) && session->heard(2) && session->heard(3));
  EXPECT_FALSE(session->heard(4));
  session->Solo(1, false);
  session->Solo(3, true);
  EXPECT_TRUE(session->heard(1) && session->heard(2) && session->heard(3) && session->heard(4));
}

// One level for each way can't tell whose sound goes there.
TEST_F(SessionTest, TwoSolosOnTheWaysOfABusLetAllOfItThrough) {
  session->Edit("buses", [](auto& song) {
    song.tracks[0].out = 3;
    song.tracks.push_back({.name = "Snare", .instrument = {}, .id = 2, .out = 3});
    song.tracks.push_back(
        {.name = "Drums", .instrument = {}, .id = 3, .bus = true, .sends = {{4, 0.0}}});
    song.tracks.push_back({.name = "Reverb", .instrument = {}, .id = 4, .bus = true});
  });
  session->Solo(1, true);
  EXPECT_FALSE(session->heard(2));
  session->Solo(4, true);
  EXPECT_TRUE(session->heard(2));
}

TEST_F(SessionTest, ACrashOnTheBusOfATrackSilencesItToo) {
  BeginLoud();
  session->AddBus(Session::Feed::kOut);
  const int bus = session->track();
  session->AddEffect(bus, effect);
  session->Select(5);
  ASSERT_TRUE(Until([&] { return session->off(); }));
  EXPECT_EQ(session->Status(), effect.name + " crashed. Bus 1 is silent");
  EXPECT_EQ(Trouble(bus), Chain(bus).at(0));
  EXPECT_FALSE(Trouble(5));
}

TEST_F(SessionTest, NothingIsHeardWhileAnEffectOnTheMixHasCrashed) {
  BeginLoud();
  session->AddEffect(engine::kMix, effect);
  ASSERT_TRUE(Until([&] { return session->off(); }));
  EXPECT_EQ(session->Status(), effect.name + " crashed. Main is silent");
  EXPECT_EQ(Trouble(5), std::nullopt);
  ASSERT_TRUE(Playing());
  Hold();
  EXPECT_TRUE(FallsSilent());
  session->RemoveEffect(Chain(engine::kMix).at(0));
  EXPECT_FALSE(session->off());
  EXPECT_TRUE(Hears(0.95f));
}

TEST_F(SessionTest, WhatIsOffCanBeTurnedOnFromATrackWithoutAnInstrument) {
  BeginLoud();
  session->AddEffect(engine::kMix, effect);
  ASSERT_TRUE(Until([&] { return session->off(); }));
  session->Edit("another", [](auto& song) {
    song.tracks.push_back({.name = "Two", .instrument = {}, .id = 9});
  });
  session->Select(9);
  EXPECT_EQ(session->Status(), effect.name + " crashed. Main is silent");
  EXPECT_TRUE(session->off());
}

// So whatever shows an alert looks the same for each of them.
TEST_F(SessionTest, AnAlertIsNeverAboutTheChosenTrack) {
  Begin();
  AddATrack();
  session->Edit("muting", [](auto& song) { song.tracks[0].mix.mute = true; });
  session->keep = [](const auto&, const auto&) { return juce::Result::fail("No room"); };
  Keep();
  for (const int track : {1, session->track(), engine::kMix}) {
    session->Select(track);
    EXPECT_EQ(session->Alert(), "Autosave failed: No room");
    EXPECT_EQ(session->Status(), track == 1 ? "Track 1 is muted" : "");
  }
}

TEST_F(SessionTest, TheKeysPlayOnWhileTheMainTrackIsChosen) {
  Begin();
  EXPECT_EQ(session->shown(), 1);
  session->Select(engine::kMix);
  EXPECT_EQ(session->shown(), engine::kMix);
  EXPECT_EQ(session->track(), 1);
  Hold();
  EXPECT_TRUE(Hears(0.25f));
  session->Select(1);
  EXPECT_EQ(session->shown(), 1);
  session->Select(engine::kMix);
  session->AddTrack();
  EXPECT_EQ(session->shown(), session->track());
  session->Select(engine::kMix);
  session->New();
  EXPECT_EQ(session->shown(), session->track());
}

TEST_F(SessionTest, TheMainTrackSaysOnlyHowItsOwnEffectsAre) {
  BeginLoud();
  session->Edit("muting", [](auto& song) { song.tracks[0].mix.mute = true; });
  session->Select(engine::kMix);
  EXPECT_EQ(session->Status(), "");
  session->Edit("unmuting", [](auto& song) { song.tracks[0].mix.mute = false; });
  session->AddEffect(engine::kMix, effect);
  EXPECT_EQ(session->Status(), "Loading " + effect.name);
  ASSERT_TRUE(Until([&] { return session->off(); }));
  EXPECT_EQ(session->Status(), effect.name + " crashed. Main is silent");
}

// As it would be for as long as the effect is gone.
TEST_F(SessionTest, AMissingEffectHidesNothingWorse) {
  Begin();
  session->AddEffect(engine::kMix, effect);
  EXPECT_TRUE(session->Status().contains("isn't installed"));
  session->Edit("muting", [](auto& song) { song.tracks[0].mix.mute = true; });
  EXPECT_EQ(session->Status(), "Track 1 is muted");
  session->keep = [](const auto&, const auto&) { return juce::Result::fail("No room"); };
  Keep();
  EXPECT_EQ(session->Alert(), "Autosave failed: No room");
}

TEST_F(SessionTest, TheSoundGoesPastAnEffectThatIsNotHere) {
  Begin();
  session->AddEffect(1, effect);
  Hold();
  EXPECT_EQ(session->Status(), effect.name + " isn't installed (bypassed)");
  EXPECT_FALSE(session->off());
  EXPECT_TRUE(Hears(0.25f));
  auto gone = effect;
  gone.fileOrIdentifier = "/nonexistent.vst3";
  session->SetInstalled({faulty, example, gone});
  ASSERT_TRUE(Until([&] { return session->off(); }));
  EXPECT_TRUE(session->Status().startsWith(effect.name + " failed to load (bypassed): "))
      << session->Status();
  EXPECT_TRUE(Hears(0.25f));
  session->AddEffect(engine::kMix, gone);
  const auto failed = [&](int id) {
    return session->engine().tracks().at(id).state == engine::Engine::State::kFailed;
  };
  ASSERT_TRUE(Until([&] { return failed(Chain(1)[0]) && failed(Chain(engine::kMix)[0]); }));
  session->TurnOn();  // All that it goes through.
  EXPECT_FALSE(session->off());
}

TEST_F(SessionTest, AHiddenPluginIsOnlyInTheSongsThatHaveIt) {
  Begin();
  session->AddEffect(engine::kMix, effect);
  session->SetInstalled({faulty, example, effect});
  int changes = 0;
  session->on_change = [&] { ++changes; };
  session->Hide(faulty, true);
  EXPECT_EQ(changes, 1);
  EXPECT_EQ(session->hidden.joinIntoString(" "), faulty.createIdentifierString());
  ASSERT_EQ(session->Instruments().size(), 1);
  EXPECT_EQ(session->Instruments()[0].name, "Example");
  session->Hide(effect, true);
  EXPECT_TRUE(session->Effects().isEmpty());
  EXPECT_TRUE(session->Others().isEmpty());
  ASSERT_TRUE(Save(home.getChildFile("Song.mqstudio")).wasOk());

  session->New();
  EXPECT_EQ(session->instrument(), nullptr);
  ASSERT_TRUE(session->Open(home.getChildFile("Song.mqstudio")).wasOk());
  EXPECT_TRUE(Playing());
  EXPECT_EQ(session->instrument()->name, "Faulty");
  session->Hide(faulty, false);
  EXPECT_EQ(session->Instruments().size(), 2);
}

TEST_F(SessionTest, SaysWhyThereIsNoInstrument) {
  EXPECT_EQ(session->NoInstruments(), "Scanning plug-ins");
  session->SetInstalled({});
  EXPECT_EQ(session->Status(), "No instruments found");
  session->SetInstalled({effect});
  EXPECT_EQ(session->NoInstruments(), "No instruments found");
  session->hidden = {example.createIdentifierString()};
  session->SetInstalled({example});
  EXPECT_EQ(session->Status(), "All instruments are hidden");
  session->Hide(example, false);
  EXPECT_EQ(session->Status(), "Choose an instrument");
  session->DeleteTrack();
  EXPECT_EQ(session->Status(), "Add a track");
}

// As when its folder no longer counts.
TEST_F(SessionTest, APluginThatIsNoLongerFoundPlaysOn) {
  Begin();
  session->SetInstalled({example});
  EXPECT_TRUE(session->playing());
  EXPECT_EQ(session->Status(), "");
  EXPECT_EQ(session->instrument()->name, "Faulty");
  Hold();
  EXPECT_TRUE(Sounds());
}

TEST_F(SessionTest, RenamingATrackIsAnEdit) {
  session->Rename(1, "  Lead ");
  EXPECT_EQ(session->song().tracks[0].name, "Lead");
  EXPECT_EQ(session->undoes(), "Rename Track");
  for (const char* const nothing : {"", "  ", "Lead"}) session->Rename(1, nothing);
  session->Rename(99, "Nobody");
  session->Undo();
  EXPECT_EQ(session->song().tracks[0].name, "Track 1");
  EXPECT_EQ(session->undoes(), "");
}

}  // namespace
}  // namespace studio
