#include "domains/media/apps/studio/session.h"

#include <gtest/gtest.h>
#include <sys/stat.h>

#include <chrono>
#include <cstdlib>
#include <functional>
#include <memory>
#include <thread>
#include <utility>
#include <vector>

#include "domains/media/libs/engine/testing/faults.h"

namespace studio {
namespace {

using engine::testing::Fault;

juce::File Runfile(const char* variable) {
  return juce::File::getCurrentWorkingDirectory().getChildFile(std::getenv(variable));
}

class SessionTest : public ::testing::Test {
 protected:
  void SetUp() override {
    setenv("KEYBOARD", "/dev/null", 1);
    home.deleteRecursively();
    faulty = Describe("FAULTY");
    example = Describe("EXAMPLE");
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
  juce::MemoryBlock Settings() const { return *session->song().tracks.at(0).instrument->settings; }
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
  // The player turns a knob.
  void Turn() {
    const auto before = Settings();
    Press(Fault::kTurnsUp);
    ASSERT_TRUE(Until([&] { return Settings() != before; }));
  }

  const juce::ScopedJuceInitialiser_GUI juce_;
  const juce::File home = juce::File(::testing::TempDir()).getChildFile("home");
  const juce::File untitled = home.getChildFile("Untitled.mqstudio");
  const juce::File song = home.getChildFile("Song.mqstudio");
  juce::PluginDescription faulty, example;
  std::unique_ptr<Session> session;
};

TEST_F(SessionTest, ANewSongStartsWithAnInstrumentAndNothingToSave) {
  EXPECT_EQ(session->name(), "Untitled");
  EXPECT_EQ(session->Status(), "Looking for plug-ins");
  session->SetInstalled({faulty, example});
  EXPECT_EQ(session->instrument()->name, "Example");  // The first by name.
  ASSERT_TRUE(Playing());
  EXPECT_TRUE(Until([&] { return !Settings().isEmpty(); }));
  EXPECT_FALSE(session->changed());
}

TEST_F(SessionTest, ANewSongStartsWithTheFavouriteOrOneOfOurs) {
  auto theirs = example;
  theirs.name = "Another";
  theirs.manufacturerName = "Somebody";
  theirs.fileOrIdentifier = "/another";
  auto effect = example;
  effect.name = "Aardvark";
  effect.isInstrument = false;
  effect.fileOrIdentifier = "/aardvark";
  session->SetInstalled({theirs, effect, faulty, example});
  EXPECT_EQ(session->instrument()->name, "Example");
  EXPECT_EQ(session->Instruments().size(), 3);
  session->favourite = faulty.createIdentifierString();
  session->New();
  EXPECT_EQ(session->instrument()->name, "Faulty");
  session->SetInstalled({theirs});
  session->New();
  EXPECT_EQ(session->instrument()->name, "Another");
}

TEST_F(SessionTest, SaysWhenThereIsNothingToPlay) {
  session->SetInstalled({});
  EXPECT_EQ(session->Status(), "No instruments are installed");
  session->SetInstalled({faulty});  // Later.
  EXPECT_EQ(session->instrument()->name, "Faulty");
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
  EXPECT_EQ(session->Status(), "Looking for Faulty");
  session->SetInstalled({faulty, example});
  ASSERT_TRUE(Playing());
  EXPECT_FALSE(Until([&] { return session->changed(); }, 1));  // It is as it was.
  EXPECT_EQ(session->song(), saved);
}

TEST_F(SessionTest, TurningAKnobIsAChange) {
  Begin();
  ASSERT_TRUE(Save(song).wasOk());
  Turn();
  EXPECT_TRUE(session->changed());
}

TEST_F(SessionTest, KeepsTheSettingsOfAPluginThatIsNotHere) {
  Begin();
  ASSERT_TRUE(Save(song).wasOk());
  const auto saved = session->song();
  session = Start();
  session->SetInstalled({example});
  ASSERT_TRUE(session->Open(song).wasOk());
  EXPECT_EQ(session->Status(), "Faulty isn't installed. The song keeps its settings.");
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
  session->SetInstrument(example);  // Which it has already.
  Keep();
  EXPECT_FALSE(project::HasAutosave(untitled));
}

TEST_F(SessionTest, SaysWhenItCannotKeepTheWork) {
  ASSERT_TRUE(home.createDirectory().wasOk());
  ASSERT_TRUE(untitled.create().wasOk());  // A file is in the way.
  Begin();
  Keep();
  EXPECT_TRUE(session->Status().startsWith("This song can't be kept safe until it is saved: "));
  ASSERT_TRUE(untitled.deleteFile());
  Keep();
  EXPECT_EQ(session->Status(), "");
}

TEST_F(SessionTest, KeepsTheWorkAgainOnceItCan) {
  Begin();
  Keep();
  const auto autosave = untitled.findChildFiles(juce::File::findFiles, false)[0];
  ASSERT_TRUE(autosave.deleteFile() && autosave.getChildFile("in the way").createDirectory());
  Turn();
  Keep();
  EXPECT_TRUE(session->Status().startsWith("This song can't be kept safe"));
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
  EXPECT_EQ(session->instrument()->name, "Faulty");
  ASSERT_TRUE(Playing());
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
  EXPECT_EQ(session->Status(), "Faulty crashed, so it is off");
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
  ASSERT_TRUE(Until([&] { return session->off(); }));
  EXPECT_TRUE(session->Status().startsWith("Faulty can't be loaded: ")) << session->Status();
  session->TurnOn();  // Which tries again.
  EXPECT_EQ(session->Status(), "Loading Faulty");
}

TEST_F(SessionTest, SaysWhenTheEngineCannotRun) {
  session = Start(juce::File("/nonexistent/engine"));
  session->SetInstalled({faulty});
  EXPECT_TRUE(Until([&] { return session->off(); }));
  EXPECT_EQ(session->Status(), "The sound engine has stopped");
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

TEST_F(SessionTest, ANewSongStartsWithTheLastInstrumentChosen) {
  Begin();
  EXPECT_EQ(session->favourite, faulty.createIdentifierString());
  session->New();
  EXPECT_EQ(session->instrument()->name, "Faulty");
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
  EXPECT_EQ(session->Status(), "Waiting for Faulty's settings");
  ASSERT_TRUE(Until([&] { return saved.has_value(); }));
  EXPECT_TRUE(saved->wasOk());
  EXPECT_NE(Settings(), before);
  EXPECT_EQ(session->Status(), "");
}

// A note that never ends, on the first track.
void Sustain(project::Project& song) {
  song.tracks.at(0).clips = {{.name = "",
                              .start = 0,
                              .length = project::kLongest,
                              .notes = std::vector<engine::Note>{{0, project::kLongest, 60}}}};
}

TEST_F(SessionTest, AnEditIsHeardAndCanBeTakenBackAndDoneAgain) {
  Begin();
  EXPECT_FALSE(session->engine().playing());
  const auto before = session->song();
  session->engine().PlaySong(0);
  session->Edit("drawing a note", [](auto& song) {
    song.tempo = {{0, 240}};
    song.tracks[0].clips = {{.name = "",
                             .start = 0,
                             .length = project::kLongest,
                             .repeat = 480,
                             .notes = std::vector<engine::Note>{{0, 240, 60}}}};
  });
  const auto after = session->song();
  EXPECT_NE(after, before);
  EXPECT_TRUE(session->changed());
  EXPECT_EQ(session->undoes(), "drawing a note");
  EXPECT_EQ(session->redoes(), "");
  EXPECT_TRUE(Sounds());

  session->Undo();
  EXPECT_EQ(session->song(), before);
  EXPECT_EQ(session->undoes(), "choosing Faulty");
  EXPECT_EQ(session->redoes(), "drawing a note");
  EXPECT_TRUE(FallsSilent());
  session->Redo();
  EXPECT_EQ(session->song(), after);
  EXPECT_EQ(session->undoes(), "drawing a note");
  EXPECT_EQ(session->redoes(), "");
  EXPECT_TRUE(Sounds());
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
  Turn();
  const auto turned = Settings();
  session->Undo();
  EXPECT_EQ(session->song().tracks[0].name, "Track 1");
  EXPECT_EQ(Settings(), turned);
  EXPECT_TRUE(session->playing());  // It was never loaded again.
  session->Redo();
  EXPECT_EQ(Settings(), turned);
}

TEST_F(SessionTest, UndoBringsBackATrackWithItsLatestSound) {
  Begin();
  Press(Fault::kTurnsQuietly);  // Which nobody hears of until it is asked.
  EXPECT_FALSE(Until([] { return false; }, 1));
  const auto before = Settings();
  session->Edit("deleting Track 1", [](auto& song) { song.tracks.clear(); });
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
  EXPECT_EQ(session->undoes(), "choosing Example");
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
  session->Edit("adding a track", [&](auto& song) {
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

TEST_F(SessionTest, RefusesAnEditThatCouldNotBeSaved) {
  Begin();
  const auto before = session->song();
  session->Edit("breaking it", [](auto& song) { song.tracks.push_back(song.tracks[0]); });
  EXPECT_EQ(session->song(), before);
  EXPECT_NE(session->undoes(), "breaking it");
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
  EXPECT_EQ(session->NewId(), 6);
  session->SetInstalled({faulty, example});  // Later than its notes.
  ASSERT_TRUE(Playing());
  session->engine().PlaySong(0);
  EXPECT_TRUE(Sounds());
  EXPECT_FALSE(Until([&] { return session->engine().position() > 960; }, 1));
}

// A sampler's settings can be tens of megabytes.
TEST_F(SessionTest, AutosavingNeverHoldsUpTheWindow) {
  session->SetInstalled({});
  session->Edit("a large one", [](auto& song) {
    song.tracks[0].instrument =
        project::Plugin{"VST3", "Gone", "Nobody", 1, juce::MemoryBlock(30'000'000, true)};
  });
  const auto start = std::chrono::steady_clock::now();
  session->Autosave();
  session->Edit("another", [](auto& song) { song.tracks[0].name = "Later"; });
  session->Autosave();  // While it is still at the first.
  EXPECT_LT(std::chrono::steady_clock::now() - start, std::chrono::milliseconds(100));
  Keep();
  Keep();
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

// Drawing it all again for each step of a knob would be too much.
TEST_F(SessionTest, TurningAKnobFurtherChangesNothingThatShows) {
  Begin();
  int changes = 0;
  session->on_change = [&] { ++changes; };
  Turn();
  EXPECT_EQ(changes, 0);  // It had changed already.
}

TEST_F(SessionTest, SaysOnceThatASavedSongHasChanged) {
  Begin();
  ASSERT_TRUE(Save(song).wasOk());
  int changes = 0;
  session->on_change = [&] { ++changes; };
  Turn();
  EXPECT_EQ(changes, 1);
}

}  // namespace
}  // namespace studio
