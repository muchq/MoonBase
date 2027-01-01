#include "domains/media/apps/studio/files.h"

#include <gtest/gtest.h>

#include "domains/media/apps/studio/answers.h"

namespace studio {
namespace {

// No plug-in is needed, as nothing here plays.
class FilesTest : public ::testing::Test {
 protected:
  FilesTest() { home.deleteRecursively(); }
  ~FilesTest() override {
    EXPECT_TRUE(dialogs.answers.empty());
    home.deleteRecursively();
  }

  static juce::PluginDescription Plugin(const juce::String& name) {
    juce::PluginDescription plugin;
    plugin.name = plugin.fileOrIdentifier = name;
    plugin.pluginFormatName = "VST3";
    plugin.uniqueId = name.hashCode();
    plugin.isInstrument = true;
    return plugin;
  }
  void Keep() {
    session.Autosave();
    session.Settle();
  }
  static project::Project Song(const juce::String& name) {
    return {{{.name = "Track 1", .instrument = project::Describe(Plugin(name))}}};
  }
  void Change(const juce::String& name) {
    session.SetInstrument(Plugin(name));
    ASSERT_TRUE(session.changed());
  }
  // Until what was asked of the engine has ended.
  void Wait() {
    for (int i = 0; i < 5; ++i) session.engine().Tick();
  }
  juce::String Instrument() const {
    const auto* const instrument = session.instrument();
    return instrument ? instrument->name : juce::String();
  }
  juce::String Saved(const juce::File& folder) const {
    project::Project song;
    if (project::Open(folder, song).failed()) return "nothing";
    return song.tracks[0].instrument->name;
  }

  const juce::ScopedJuceInitialiser_GUI juce_;
  const juce::File home = juce::File(::testing::TempDir()).getChildFile("home");
  const juce::File untitled = home.getChildFile("Untitled.mqstudio");
  const juce::File song = home.getChildFile("Song.mqstudio");
  const juce::File other = home.getChildFile("Other.mqstudio");
  Session session{juce::File("/nonexistent/engine"), untitled};
  Answers dialogs;
  Files files{session, dialogs};
  int quits = 0;
};

TEST_F(FilesTest, SavingAsksWhereOnlyTheFirstTime) {
  Change("One");
  dialogs.folder = home.getChildFile("Song");  // It gets its extension.
  files.Save();
  Wait();
  EXPECT_EQ(dialogs.suggested.getFileName(), "Untitled.mqstudio");
  EXPECT_EQ(Saved(song), "One");
  dialogs.folder = other;
  Change("Two");
  files.Save();
  Wait();
  EXPECT_EQ(Saved(song), "Two");
  EXPECT_FALSE(other.exists());
  files.SaveAs();
  Wait();
  EXPECT_EQ(dialogs.suggested.getParentDirectory(), home);
  EXPECT_EQ(Saved(other), "Two");
  EXPECT_EQ(session.folder(), other);
  EXPECT_TRUE(dialogs.asked.isEmpty());
}

TEST_F(FilesTest, SavingOverAnotherSongAsksFirst) {
  ASSERT_TRUE(project::Save(Song("Theirs"), song).wasOk());
  Change("One");
  dialogs.folder = song;
  dialogs.answers = {"Cancel"};
  files.Save();
  Wait();
  EXPECT_EQ(Saved(song), "Theirs");
  EXPECT_TRUE(session.changed());
  dialogs.answers = {"Replace"};
  files.Save();
  Wait();
  EXPECT_EQ(Saved(song), "One");
  EXPECT_EQ(dialogs.asked[1], "Song already exists. Replace it?");
  files.SaveAs();  // Where it is.
  Wait();
  EXPECT_EQ(dialogs.asked.size(), 2);
}

TEST_F(FilesTest, AFailedSaveStopsWhatWasToFollow) {
  Change("One");
  dialogs.folder = juce::File("/dev/null/Song");
  dialogs.answers = {"Save", "OK"};
  files.Quit([&] { ++quits; });
  Wait();
  EXPECT_EQ(quits, 0);
  EXPECT_TRUE(session.changed());
  EXPECT_TRUE(dialogs.asked[1].isNotEmpty());
}

TEST_F(FilesTest, NothingIsAskedWhenThereIsNothingToSave) {
  ASSERT_TRUE(project::Save(Song("Theirs"), song).wasOk());
  dialogs.folder = song;
  files.Open();
  Wait();
  EXPECT_EQ(Instrument(), "Theirs");
  files.New();
  Wait();
  EXPECT_EQ(Instrument(), "");
  files.Quit([&] { ++quits; });
  Wait();
  EXPECT_EQ(quits, 1);
  EXPECT_TRUE(dialogs.asked.isEmpty());
}

TEST_F(FilesTest, WorkIsSavedBeforeTheNextSong) {
  Change("One");
  dialogs.folder = song;
  dialogs.answers = {"Save"};
  files.New();
  Wait();
  EXPECT_EQ(dialogs.asked[0], "Save changes to Untitled?");
  EXPECT_EQ(Saved(song), "One");
  EXPECT_EQ(session.name(), "Untitled");
  EXPECT_FALSE(session.changed());
}

TEST_F(FilesTest, WorkThatIsNotWantedGoes) {
  Change("One");
  Keep();
  dialogs.answers = {"Don't Save"};
  files.Quit([&] { ++quits; });
  Wait();
  EXPECT_EQ(quits, 1);
  EXPECT_FALSE(project::HasAutosave(untitled));
}

TEST_F(FilesTest, CancellingLeavesTheSongOpen) {
  Change("One");
  Keep();
  dialogs.answers = {"Cancel"};
  files.New();
  Wait();
  EXPECT_EQ(Instrument(), "One");
  EXPECT_TRUE(project::HasAutosave(untitled));
}

TEST_F(FilesTest, ChoosingNoSongToOpenKeepsTheWork) {
  Change("One");
  Keep();
  files.Open();
  Wait();
  EXPECT_EQ(Instrument(), "One");
  EXPECT_TRUE(session.changed());
  EXPECT_TRUE(project::HasAutosave(untitled));
  EXPECT_TRUE(dialogs.asked.isEmpty());
}

// The window still works while the system's own chooser is open.
TEST_F(FilesTest, WorkDoneWhileChoosingASongIsAskedAbout) {
  ASSERT_TRUE(project::Save(Song("Theirs"), song).wasOk());
  dialogs.chooses_later = true;
  files.Open();
  Wait();
  Change("One");
  dialogs.answers = {"Cancel"};
  ASSERT_TRUE(dialogs.choosing != nullptr);
  dialogs.choosing(song);
  Wait();
  EXPECT_EQ(dialogs.asked[0], "Save changes to Untitled?");
  EXPECT_EQ(Instrument(), "One");
}

TEST_F(FilesTest, WorkDoneWhileAskedAboutKeptWorkIsAskedAboutToo) {
  ASSERT_TRUE(project::Save(Song("Saved"), song).wasOk());
  ASSERT_TRUE(project::Autosave(Song("Kept"), song).wasOk());
  dialogs.folder = song;
  files.Open();
  Wait();
  Change("One");
  dialogs.answers = {"Cancel"};
  ASSERT_TRUE(dialogs.waiting != nullptr);
  dialogs.waiting(0);  // Delete it.
  Wait();
  EXPECT_EQ(dialogs.asked[1], "Save changes to Untitled?");
  EXPECT_EQ(Instrument(), "One");
  EXPECT_TRUE(project::HasAutosave(song));  // As it was never opened.
}

TEST_F(FilesTest, SaysWhyASongCannotBeOpened) {
  dialogs.folder = home.getChildFile("Nothing");
  dialogs.answers = {"OK"};
  files.Open();
  Wait();
  EXPECT_TRUE(dialogs.asked[0].startsWith("No song found in ")) << dialogs.asked[0];
}

TEST_F(FilesTest, OffersWhatWasKeptOfTheLastSong) {
  ASSERT_TRUE(project::Save(Song("Saved"), song).wasOk());
  ASSERT_TRUE(project::Autosave(Song("Kept"), song).wasOk());
  dialogs.answers = {"Recover"};
  files.Start(song);
  Wait();
  EXPECT_EQ(dialogs.asked[0], "MuchQ Studio quit unexpectedly. Recover unsaved changes to Song?");
  EXPECT_EQ(Instrument(), "Kept");
  EXPECT_TRUE(session.changed());
  EXPECT_EQ(files.recent(), std::vector{song});
}

TEST_F(FilesTest, WhatIsDiscardedTakesItsSoundsWithIt) {
  ASSERT_TRUE(project::Autosave(Song("Kept"), untitled).wasOk());
  const auto sound = project::SoundFile(untitled, "Pad.wav");
  ASSERT_TRUE(sound.create().wasOk());
  dialogs.answers = {"Discard"};
  files.Start({});
  Wait();
  EXPECT_FALSE(sound.exists());
}

TEST_F(FilesTest, OffersWhatWasKeptOfASongThatWasNeverSaved) {
  ASSERT_TRUE(project::Autosave(Song("Kept"), untitled).wasOk());
  dialogs.answers = {"Recover"};
  files.Start({});
  Wait();
  EXPECT_EQ(dialogs.asked[0],
            "MuchQ Studio quit unexpectedly. Recover unsaved changes to Untitled?");
  EXPECT_EQ(Instrument(), "Kept");
  EXPECT_TRUE(files.recent().empty());
}

TEST_F(FilesTest, DeletesWhatWasKeptOnlyWhenTold) {
  ASSERT_TRUE(project::Autosave(Song("Kept"), untitled).wasOk());
  files.Start({});
  ASSERT_TRUE(dialogs.waiting != nullptr);
  EXPECT_TRUE(project::HasAutosave(untitled));
  dialogs.waiting(0);
  EXPECT_FALSE(project::HasAutosave(untitled));
  EXPECT_EQ(Instrument(), "");
}

TEST_F(FilesTest, OffersBothWhenBothWereKept) {
  ASSERT_TRUE(project::Save(Song("Saved"), song).wasOk());
  ASSERT_TRUE(project::Autosave(Song("Kept"), song).wasOk());
  ASSERT_TRUE(project::Autosave(Song("New"), untitled).wasOk());
  dialogs.answers = {"Discard", "Recover"};
  files.Start(song);
  Wait();
  EXPECT_EQ(Instrument(), "Kept");
}

TEST_F(FilesTest, OpeningASongOffersWhatWasKeptOfIt) {
  ASSERT_TRUE(project::Save(Song("Saved"), song).wasOk());
  ASSERT_TRUE(project::Autosave(Song("Kept"), song).wasOk());
  dialogs.folder = song;
  dialogs.answers = {"Discard"};
  files.Open();
  Wait();
  EXPECT_EQ(Instrument(), "Saved");
  EXPECT_FALSE(project::HasAutosave(song));
  EXPECT_EQ(files.recent(), std::vector{song});
}

TEST_F(FilesTest, OpeningTheSameSongAgainOffersNothing) {
  ASSERT_TRUE(project::Save(Song("Saved"), song).wasOk());
  dialogs.folder = song;
  files.Open();
  Wait();
  Change("Two");
  Keep();
  dialogs.answers = {"Don't Save"};
  files.Open();
  Wait();
  EXPECT_EQ(Instrument(), "Saved");
  EXPECT_EQ(dialogs.asked.size(), 1);
}

TEST_F(FilesTest, NothingIsWrittenOverWorkThatIsStillOffered) {
  ASSERT_TRUE(project::Autosave(Song("Kept"), untitled).wasOk());
  files.Start({});
  Change("One");
  Keep();
  ASSERT_TRUE(dialogs.waiting != nullptr);
  dialogs.waiting(1);  // Open it.
  EXPECT_EQ(Instrument(), "Kept");
  EXPECT_TRUE(project::HasAutosave(untitled));
}

// As after going back to an older version of the app.
TEST_F(FilesTest, KeptWorkThatCannotBeOpenedStays) {
  ASSERT_TRUE(untitled.createDirectory().wasOk());
  ASSERT_TRUE(project::Autosave(Song("Kept"), untitled).wasOk());
  const auto kept = untitled.findChildFiles(juce::File::findFiles, false)[0];
  ASSERT_TRUE(kept.replaceWithText(R"({"version": 1000})"));
  dialogs.answers = {"Recover", "OK"};
  files.Start({});
  Change("One");
  Keep();
  EXPECT_TRUE(project::HasAutosave(untitled));
  int left = 0;
  for (const auto& file : untitled.findChildFiles(juce::File::findFiles, false)) {
    if (!file.loadFileAsString().contains("1000")) continue;
    ++left;
    EXPECT_TRUE(dialogs.asked[1].contains(file.getFullPathName())) << dialogs.asked[1];
  }
  EXPECT_EQ(left, 1);
}

// A folder that is shared can be here only in part, for now.
TEST_F(FilesTest, KeptWorkWhoseSettingsAreNotHereYetIsOfferedAgain) {
  auto kept = Song("Kept");
  kept.tracks[0].instrument->settings = juce::MemoryBlock("sound", 5);
  ASSERT_TRUE(project::Save(Song("Saved"), song).wasOk());
  ASSERT_TRUE(project::Autosave(kept, song).wasOk());
  const auto settings = song.getChildFile("settings"), away = home.getChildFile("away");
  ASSERT_TRUE(settings.moveFileTo(away));
  dialogs.answers = {"Recover", "OK"};
  files.Start(song);
  EXPECT_TRUE(dialogs.asked[1].contains("autosave.json")) << dialogs.asked[1];
  ASSERT_TRUE(away.moveFileTo(settings));
  dialogs.answers = {"Recover"};
  files.Start(song);
  EXPECT_EQ(session.song(), kept);
}

// A chooser that starts on a folder that is there opens it.
TEST_F(FilesTest, SuggestsANameThatIsFree) {
  Change("One");
  dialogs.folder = song;
  files.Save();
  Wait();
  files.SaveAs();
  Wait();
  EXPECT_EQ(dialogs.suggested.getParentDirectory(), home);
  EXPECT_EQ(dialogs.suggested.getFileExtension(), kExtension);
  EXPECT_FALSE(dialogs.suggested.exists());
}

TEST_F(FilesTest, ASongDoesNotGoInsideAnother) {
  ASSERT_TRUE(project::Save(Song("Theirs"), song).wasOk());
  Change("One");
  dialogs.folder = song.getChildFile("Mine");
  dialogs.answers = {"OK"};
  files.Save();
  Wait();
  EXPECT_FALSE(session.folder());
  EXPECT_FALSE(song.getChildFile("Mine.mqstudio").exists());
  EXPECT_EQ(dialogs.asked[0],
            "That folder is inside another song, Song. Choose a different location.");
}

TEST_F(FilesTest, OneQuestionAtATime) {
  Change("One");
  files.New();
  Wait();
  files.Quit([&] { ++quits; });
  files.Save();
  Wait();
  EXPECT_EQ(dialogs.asked.size(), 1);
  dialogs.waiting(2);  // Cancel.
  dialogs.answers = {"Don't Save"};
  files.Quit([&] { ++quits; });
  Wait();
  EXPECT_EQ(quits, 1);
}

TEST_F(FilesTest, KeepsTheLastSongsNewestFirst) {
  int changes = 0;
  files.on_recent = [&] { ++changes; };
  EXPECT_TRUE(files.recent().empty());
  for (const auto& each : {song, other}) {
    dialogs.folder = each;
    files.SaveAs();
    Wait();
  }
  EXPECT_EQ(files.recent(), (std::vector{other, song}));
  EXPECT_EQ(changes, 2);
  files.Save();
  Wait();
  EXPECT_EQ(changes, 2);  // As it is first already.
  files.OpenRecent(song);
  Wait();
  EXPECT_EQ(session.folder(), song);
  EXPECT_EQ(files.recent(), (std::vector{song, other}));
  dialogs.folder = other;
  files.Open();
  Wait();
  EXPECT_EQ(files.recent(), (std::vector{other, song}));
}

TEST_F(FilesTest, ARecentSongAsksAboutUnsavedWorkFirst) {
  dialogs.folder = song;
  files.SaveAs();
  Wait();
  session.New();
  Change("One");
  dialogs.answers = {"Cancel"};
  files.OpenRecent(song);
  Wait();
  EXPECT_FALSE(session.folder());
  EXPECT_TRUE(session.changed());
}

// It may be on a drive that isn't there now.
TEST_F(FilesTest, ARecentSongThatIsGoneIsStillListed) {
  files.SetRecent({other, song});
  dialogs.answers = {"OK"};
  files.OpenRecent(song);
  Wait();
  EXPECT_EQ(dialogs.asked.size(), 1);
  EXPECT_FALSE(session.folder());
  EXPECT_EQ(files.recent(), (std::vector{other, song}));
}

TEST_F(FilesTest, KeepsNoMoreThanTenSongs) {
  std::vector<juce::File> many;
  for (int i = 0; i < 12; ++i) many.push_back(home.getChildFile(juce::String(i) + kExtension));
  files.SetRecent(many);
  EXPECT_EQ(files.recent().size(), Files::kMostRecent);
  EXPECT_EQ(files.recent().front(), many.front());
  files.SetRecent({});
  EXPECT_TRUE(files.recent().empty());
}

}  // namespace
}  // namespace studio
