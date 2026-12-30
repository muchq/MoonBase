#include "domains/media/apps/studio/session.h"

#include <gtest/gtest.h>
#include <sys/stat.h>

#include <chrono>
#include <cstdlib>
#include <functional>
#include <memory>
#include <thread>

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
  juce::MemoryBlock Settings() const { return session->song().tracks.at(0).instrument->settings; }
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
  session->Autosave();
  EXPECT_TRUE(project::HasAutosave(untitled));
  Turn();
  session->Autosave();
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
  session->Autosave();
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
  session->Autosave();
  EXPECT_FALSE(project::HasAutosave(untitled));
  session->SetInstrument(example);  // Which it has already.
  session->Autosave();
  EXPECT_FALSE(project::HasAutosave(untitled));
}

TEST_F(SessionTest, SaysWhenItCannotKeepTheWork) {
  ASSERT_TRUE(home.createDirectory().wasOk());
  ASSERT_TRUE(untitled.create().wasOk());  // A file is in the way.
  Begin();
  session->Autosave();
  EXPECT_TRUE(session->Status().startsWith("This song can't be kept safe until it is saved: "));
  ASSERT_TRUE(untitled.deleteFile());
  session->Autosave();
  EXPECT_EQ(session->Status(), "");
}

TEST_F(SessionTest, KeepsTheWorkAgainOnceItCan) {
  Begin();
  session->Autosave();
  const auto autosave = untitled.findChildFiles(juce::File::findFiles, false)[0];
  ASSERT_TRUE(autosave.deleteFile() && autosave.getChildFile("in the way").createDirectory());
  Turn();
  session->Autosave();
  EXPECT_TRUE(session->Status().startsWith("This song can't be kept safe"));
  ASSERT_TRUE(autosave.deleteRecursively() && autosave.replaceWithText("old"));
  session->Autosave();
  project::Project kept;
  ASSERT_TRUE(project::OpenAutosave(untitled, kept).wasOk());
  EXPECT_EQ(kept, session->song());
}

TEST_F(SessionTest, TheNextSongTakesNothingFromTheLast) {
  Begin();
  session->Autosave();
  session->New();
  EXPECT_FALSE(session->changed());
  EXPECT_FALSE(project::HasAutosave(untitled));
  EXPECT_EQ(session->instrument()->name, "Faulty");
  ASSERT_TRUE(Playing());
  EXPECT_FALSE(Until([&] { return session->changed(); }, 1));
}

TEST_F(SessionTest, ASongThatCannotBeOpenedChangesNothing) {
  Begin();
  session->Autosave();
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
  session->Autosave();
  ASSERT_TRUE(session->Open(song).wasOk());
  EXPECT_EQ(session->song(), saved);
  EXPECT_FALSE(session->changed());
  EXPECT_FALSE(project::HasAutosave(song));
}

TEST_F(SessionTest, AFailedSaveKeepsTheWork) {
  Begin();
  session->Autosave();
  EXPECT_TRUE(Save(juce::File("/dev/null/Song.mqstudio")).failed());
  EXPECT_TRUE(session->changed());
  EXPECT_FALSE(session->folder());
  EXPECT_TRUE(project::HasAutosave(untitled));
}

TEST_F(SessionTest, DiscardingLeavesNothingToRecover) {
  Begin();
  session->Autosave();
  session->Discard();
  session->Autosave();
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
  EXPECT_FALSE(Until([&] { return session->instrument()->name != "Faulty"; }, 1));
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
  session->Autosave();
  ASSERT_TRUE(Until([&] { return !Settings().isEmpty(); }));
  session->Autosave();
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
