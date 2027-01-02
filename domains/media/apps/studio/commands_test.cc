#include "domains/media/apps/studio/commands.h"

#include <gtest/gtest.h>

#include "domains/media/apps/studio/answers.h"
#include "domains/media/libs/engine/testing/wav.h"

namespace studio {
namespace {

class CommandsTest : public ::testing::Test {
 protected:
  CommandsTest() { home.deleteRecursively(); }
  ~CommandsTest() override { home.deleteRecursively(); }

  void Press(int key, int modifiers = juce::ModifierKeys::commandModifier) {
    commands.keys().keyPressed({key, modifiers, 0}, &window);
    for (int i = 0; i < 5; ++i) session.engine().Tick();
  }
  juce::String Items(const juce::String& name) {
    juce::StringArray texts;
    const auto menu = commands.getMenuForIndex(commands.getMenuBarNames().indexOf(name), name);
    for (juce::PopupMenu::MenuItemIterator each(menu); each.next();)
      if (const auto& item = each.getItem(); !item.isSeparator)
        texts.add(item.text + (item.isEnabled ? "" : " (off)") + (item.isTicked ? " (on)" : ""));
    return texts.joinIntoString(", ");
  }

  void Choose(const juce::String& name, const juce::String& text) {
    const int index = commands.getMenuBarNames().indexOf(name);
    const auto menu = commands.getMenuForIndex(index, name);
    for (juce::PopupMenu::MenuItemIterator each(menu); each.next();)
      if (each.getItem().text == text)
        each.getItem().commandManager->invokeDirectly(each.getItem().itemID, false);
  }

  const juce::ScopedJuceInitialiser_GUI juce_;
  const juce::File home = juce::File(::testing::TempDir()).getChildFile("home");
  const juce::File song = home.getChildFile("Song.mqstudio");
  const juce::File other = home.getChildFile("Other.mqstudio");
  Session session{juce::File("/nonexistent/engine"), home.getChildFile("Untitled.mqstudio")};
  Answers dialogs;
  Files files{session, dialogs};
  Transport transport{session};
  Arrangement arrangement{session, transport};
  Commands commands{session, files, transport, arrangement};
  juce::Component window;
};

TEST_F(CommandsTest, EachKeyDoesWhatItSays) {
  dialogs.folder = song;
  Press('s');
  EXPECT_EQ(session.folder(), song);
  dialogs.folder = other;
  Press('s');
  EXPECT_EQ(session.folder(), song);
  Press('s', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier);
  EXPECT_EQ(session.folder(), other);
  Press('n');
  EXPECT_FALSE(session.folder());
  dialogs.folder = song;
  Press('o');
  EXPECT_EQ(session.folder(), song);
  Press('n', 0);  // Which may be a note.
  EXPECT_EQ(session.folder(), song);
}

TEST_F(CommandsTest, TheMenuHasThemAll) {
  EXPECT_EQ(Items("File"),
            "New, Open..., Open Recent (off), Save, Save As..., Import Audio..., Export Song... "
            "(off), Export "
            "Loop... (off), "
            "Export Selection... (off), Export Tracks... (off), About MuchQ Studio, "
            "Settings..., Quit");
}

TEST_F(CommandsTest, OpensTheSettingsAndAbout) {
  juce::StringArray opened;
  commands.on_settings = [&] { opened.add("settings"); };
  commands.on_about = [&] { opened.add("about"); };
  Press(',');
  Choose("File", "About MuchQ Studio");
  EXPECT_EQ(opened.joinIntoString(", "), "settings, about");
  const auto menu = commands.OfTheApp();
  juce::PopupMenu::MenuItemIterator first(menu);
  ASSERT_TRUE(first.next());
  EXPECT_EQ(first.getItem().text, "About MuchQ Studio");
}

TEST_F(CommandsTest, ExportsWhatThereIs) {
  session.Edit("writing", [](auto& song) {
    song.tracks[0].clips = {{.id = 1, .name = "", .length = 960}};
    song.tracks[0].places = {{1, 0, 960}};
  });
  EXPECT_TRUE(
      Items("File").contains("Export Song..., Export Loop... (off), Export Selection... (off), "
                             "Export Tracks..., About MuchQ Studio, Settings..., Quit"));
  Press('l');
  EXPECT_TRUE(
      Items("File").contains("Export Song..., Export Loop..., Export Selection... (off), "));
  Press('e');
  EXPECT_EQ(dialogs.suggested.getFileName(), "Untitled.wav");
  Press('e', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier);
  EXPECT_EQ(dialogs.suggested.getFileName(), "Untitled loop.wav");
  Choose("File", "Export Tracks...");
  EXPECT_EQ(dialogs.suggested.getFileName(), "Untitled tracks");
}

TEST_F(CommandsTest, ExportsWhatIsSelected) {
  arrangement.setSize(800, 200);
  session.Edit("a clip", [](auto& song) {
    song.tracks[0].clips = {{.id = 1, .name = "", .length = 3840}};
    song.tracks[0].places = {{1, 3840, 3840}};
  });
  const auto now = juce::Time::getCurrentTime();
  const auto event = [&](double tick) {
    const auto y = Arrangement::kRuler + 5;
    const juce::Point<int> from(arrangement.XOf(960), y), at(arrangement.XOf(tick), y);
    return juce::MouseEvent{juce::Desktop::getInstance().getMainMouseSource(),
                            at.toFloat(),
                            {},
                            0.0f,
                            0.0f,
                            0.0f,
                            0.0f,
                            0.0f,
                            &arrangement,
                            &arrangement,
                            now,
                            from.toFloat(),
                            now,
                            1,
                            true};
  };
  arrangement.mouseDown(event(960));
  arrangement.mouseDrag(event(3840));
  arrangement.mouseUp(event(3840));
  EXPECT_TRUE(Items("File").contains("Export Selection..., "));
  Choose("File", "Export Selection...");
  EXPECT_EQ(dialogs.suggested.getFileName(), "Untitled selection.wav");
  arrangement.roll().Open({1, {1, 3840, 3840}});  // Over what is selected.
  EXPECT_TRUE(Items("File").contains("Export Selection... (off), "));
}

TEST_F(CommandsTest, PlaysAndRecords) {
  EXPECT_EQ(Items("Transport"), "Play, Return to Start, Record, Loop, Metronome, Count-In (on)");
  Press(juce::KeyPress::spaceKey, 0);
  EXPECT_TRUE(transport.playing());
  Press('r');
  EXPECT_TRUE(transport.recording());
  Press('l');
  Press('k');
  EXPECT_EQ(Items("Transport"),
            "Play (on), Return to Start, Record (on), Loop (on), Metronome (on), Count-In (on)");
  Press(juce::KeyPress::spaceKey, 0);
  EXPECT_FALSE(transport.playing());
  Press('k', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier);
  EXPECT_FALSE(transport.counts_in());
  transport.GoTo(5000);
  Press(juce::KeyPress::returnKey, 0);
  EXPECT_EQ(transport.position(), 0);
  Press('=');
  EXPECT_EQ(arrangement.XOf(960) - arrangement.XOf(0), 32);
  Press('-');
  Press('-');
  EXPECT_EQ(arrangement.XOf(960) - arrangement.XOf(0), 8);
}

// Which comes as more presses.
TEST_F(CommandsTest, AKeyThatIsHeldTogglesOnce) {
  bool down = true;
  commands.is_down = [&](const juce::KeyPress&) { return down; };
  const auto state = [&] { commands.keys().keyStateChanged(down, &window); };
  const auto hold = [&](int key, int modifiers) {
    for (int i = 0; i < 4; ++i) state(), Press(key, modifiers);
  };
  hold(juce::KeyPress::spaceKey, 0);
  EXPECT_TRUE(transport.playing());
  const auto menu = commands.getMenuForIndex(3, "Transport");
  juce::PopupMenu::MenuItemIterator first(menu);
  ASSERT_TRUE(first.next());
  first.getItem().commandManager->invokeDirectly(first.getItem().itemID, false);
  EXPECT_FALSE(transport.playing());  // The menu is no key.
  transport.Play();
  down = false, state(), down = true;
  hold(juce::KeyPress::spaceKey, 0);
  EXPECT_FALSE(transport.playing());
  hold('l', juce::ModifierKeys::commandModifier);
  EXPECT_TRUE(transport.looping());
  hold('-', juce::ModifierKeys::commandModifier);  // This one goes on.
  EXPECT_EQ(arrangement.XOf(3840) - arrangement.XOf(0), 8);
}

TEST_F(CommandsTest, AddsAndDeletesTracks) {
  EXPECT_EQ(
      Items("Track"),
      "Add MIDI Track, Add Audio Track, Add Bus, Rename Track..., Group into New Bus, Send "
      "to New Bus, "
      "Use as Modulator (off), Bounce in Place (off), Bounce to New Track (off), Delete Track");
  Press('t');
  EXPECT_EQ(session.song().tracks.size(), 2u);
  Press(juce::KeyPress::backspaceKey);
  Press(juce::KeyPress::backspaceKey);
  EXPECT_TRUE(session.song().tracks.empty());
  EXPECT_EQ(
      Items("Track"),
      "Add MIDI Track, Add Audio Track, Add Bus, Rename Track... (off), Group into New Bus (off), "
      "Send to New Bus (off), Use as Modulator (off), Bounce in Place (off), Bounce to New Track "
      "(off), Delete Track (off)");
}

// Where the song is, on the chosen track if it can have them.
TEST_F(CommandsTest, ImportsAudio) {
  home.createDirectory();
  const auto hit = home.getChildFile("Hit.wav");
  engine::testing::WriteSound(hit, engine::testing::Ramp(8000, 0.5f, 0.0f, 1), 8000);
  transport.GoTo(960);
  dialogs.sounds = {hit, hit};
  Press('i', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier);
  ASSERT_EQ(session.song().tracks.size(), 3u);
  EXPECT_EQ(session.song().tracks[2].places[0].start, 960);
  session.DeleteTrack();
  session.DeleteTrack();
  Choose("Track", "Add Audio Track");
  Choose("File", "Import Audio...");
  ASSERT_EQ(session.song().tracks.size(), 2u);
  EXPECT_EQ(session.song().tracks[1].places.size(), 2u);
  const auto before = session.song();
  dialogs.sounds = {};  // The player chose none.
  Choose("File", "Import Audio...");
  EXPECT_EQ(session.song(), before);
}

TEST_F(CommandsTest, TheTrackMenuRoutesTheChosenTrack) {
  const int track = session.track();
  Choose("Track", "Send to New Bus");
  EXPECT_EQ(project::Find(session.song(), track)->sends.size(), 1u);
  session.Select(track);
  Choose("Track", "Group into New Bus");
  EXPECT_EQ(project::Find(session.song(), track)->out, session.track());
  session.Select(track);
  session.Edit("an instrument",
               [&](auto& song) { project::Find(song, track)->instrument.emplace(); });
  Choose("Track", "Use as Modulator");
  EXPECT_TRUE(project::Find(session.song(), track)->mover);
  EXPECT_TRUE(Items("Track").contains(
      "Group into New Bus (off), Send to New Bus (off), Use as Modulator (on)"));
  Choose("Track", "Use as Modulator");
  EXPECT_FALSE(project::Find(session.song(), track)->mover);
}

TEST_F(CommandsTest, BouncesATrackThatHasClips) {
  std::vector<Bounce> bounces;
  session.on_bounce = [&](const Bounce& what) { bounces.push_back(what); };
  session.Edit("a clip", [&](auto& song) {
    song.tracks[0].clips = {{.id = 90, .name = "", .length = 960}};
    song.tracks[0].places = {{.clip = 90, .start = 0, .length = 960}};
  });
  Choose("Track", "Bounce in Place");
  Choose("Track", "Bounce to New Track");
  ASSERT_EQ(bounces.size(), 2u);
  EXPECT_EQ(bounces[0].track, session.track());
  EXPECT_TRUE(bounces[0].in_place);
  EXPECT_FALSE(bounces[1].in_place || bounces[1].clip);
}

TEST_F(CommandsTest, TheMainTrackIsNotRenamedOrDeleted) {
  session.Select(engine::kMix);
  EXPECT_EQ(
      Items("Track"),
      "Add MIDI Track, Add Audio Track, Add Bus, Rename Track... (off), Group into New Bus (off), "
      "Send to New Bus (off), Use as Modulator (off), Bounce in Place (off), Bounce to New Track "
      "(off), Delete Track (off)");
  Press(juce::KeyPress::backspaceKey);
  EXPECT_EQ(session.song().tracks.size(), 1u);
}

TEST_F(CommandsTest, DuplicatesAndDeletesTheClipThatIsChosen) {
  arrangement.setSize(800, 200);
  session.on_change = [this] { arrangement.Refresh(); };
  session.Edit("a clip", [](auto& song) {
    song.tracks[0].clips = {{.id = 2, .name = "", .length = 3840}};
    song.tracks[0].places = {{.clip = 2, .start = 0, .length = 3840}};
  });
  const juce::Point<float> at(static_cast<float>(arrangement.XOf(960)), Arrangement::kRuler + 5.0f);
  const auto now = juce::Time::getCurrentTime();
  const juce::MouseEvent press{juce::Desktop::getInstance().getMainMouseSource(),
                               at,
                               juce::ModifierKeys::leftButtonModifier,
                               0.0f,
                               0.0f,
                               0.0f,
                               0.0f,
                               0.0f,
                               &arrangement,
                               &arrangement,
                               now,
                               at,
                               now,
                               1,
                               false};
  arrangement.mouseDown(press);
  EXPECT_TRUE(Items("Edit").endsWith(
      "Cut (off), Copy (off), Paste (off), Duplicate Clip, Delete Clip, Select All (off), "
      "Select None (off), Split Clip at Playhead (off), Make Clip Unique (off), Bounce Clip to New "
      "Track"));
  transport.GoTo(960);
  EXPECT_TRUE(Items("Edit").contains("Split Clip at Playhead, "));
  Press('b');
  EXPECT_EQ(session.undoes(), "Split Clip");
  session.Undo();
  arrangement.mouseDown(press);
  Press('d');
  EXPECT_EQ(session.song().tracks[0].places.size(), 2u);
  Press(juce::KeyPress::backspaceKey, 0);
  EXPECT_EQ(session.song().tracks[0].places.size(), 1u);
  Press('z');
  EXPECT_EQ(session.song().tracks[0].places.size(), 2u);
  arrangement.mouseDown(press);
  Press(juce::KeyPress::deleteKey, 0);  // PC keyboards have both.
  EXPECT_EQ(session.song().tracks[0].places.size(), 1u);
  dynamic_cast<juce::Button&>(
      *arrangement.findChildWithID("heads")->getChildComponent(0)->findChildWithID("automation"))
      .onClick();
  auto& lane = dynamic_cast<Lane&>(*arrangement.findChildWithID("lanes")->getChildComponent(0));
  lane.mouseDown(press.withNewPosition(lane.PlaceOf({0, 0.0f})));
  lane.mouseUp(press);
  EXPECT_EQ(session.song().tracks[0].curves.volume.size(), 1u);
  EXPECT_TRUE(Items("Edit").contains("Duplicate (off), Delete Point, Select All (off)"));
  Press(juce::KeyPress::backspaceKey, 0);
  EXPECT_TRUE(session.song().tracks[0].curves.volume.empty());
  session.on_change = [] {};
}

TEST_F(CommandsTest, TheNotesMenuIsForTheRoll) {
  arrangement.setSize(800, 200);
  session.on_change = [this] { arrangement.Refresh(); };
  const std::vector<engine::Note> notes{{0, 960}, {970, 960}};
  session.Edit("a clip", [&](auto& song) {
    song.tracks[0].clips = {{.id = 2, .name = "", .length = 3840, .notes = notes}};
    song.tracks[0].places = {{2, 0, 3840}, {2, 3840, 3840}};
  });
  const auto written = [&] { return *session.song().tracks[0].clips.back().notes; };
  const auto off =
      "Piano Roll (off), Pencil (off), Quantize Notes (off), Move Up (off), Move Down (off), "
      "Octave Up "
      "(off), "
      "Octave Down (off), Move Left (off), Move Right (off)";
  EXPECT_EQ(Items("Notes"), off);
  arrangement.roll().Open({1, {2, 0, 3840}});
  arrangement.Refresh();
  EXPECT_EQ(
      Items("Notes"),
      "Piano Roll (on), Pencil, Quantize Notes, Move Up (off), Move Down (off), Octave Up (off), "
      "Octave Down (off), Move Left (off), Move Right (off)");
  EXPECT_EQ(Items("Edit"),
            "Undo a clip, Redo (off), Cut (off), Copy (off), Paste (off), Duplicate (off), "
            "Delete (off), Select All, Select None (off), Split Clip at Playhead (off), Make Clip "
            "Unique, Bounce Clip to New Track");
  Press(juce::KeyPress::backspaceKey, 0);  // Not the clip.
  EXPECT_EQ(session.undoes(), "a clip");
  Press('u');
  EXPECT_EQ(written()[1].start, 960);
  Press('a');
  EXPECT_EQ(arrangement.roll().chosen().size(), 2u);
  EXPECT_TRUE(
      Items("Edit").contains("Cut, Copy, Paste (off), Duplicate Notes, Delete Notes, Select All, "
                             "Select None, Split Clip at Playhead (off), Make Clip Unique, Bounce "
                             "Clip to New Track"));
  EXPECT_TRUE(
      Items("Notes").endsWith("Quantize Notes, Move Up, Move Down, Octave Up, "
                              "Octave Down, Move Left, Move Right"));
  Press(juce::KeyPress::backspaceKey, 0);
  EXPECT_TRUE(written().empty());
  EXPECT_EQ(Items("Notes"),
            "Piano Roll (on), Pencil, Quantize Notes (off), Move Up (off), Move Down (off), Octave "
            "Up (off), "
            "Octave Down (off), Move Left (off), Move Right (off)");
  Choose("Edit", "Make Clip Unique");
  EXPECT_EQ(session.undoes(), "Make Clip Unique");
  Press('p');
  EXPECT_FALSE(arrangement.roll().isVisible());
  EXPECT_EQ(Items("Notes"),
            "Piano Roll, Pencil (off), Quantize Notes (off), Move Up (off), Move Down (off), "
            "Octave Up (off), "
            "Octave Down (off), Move Left (off), Move Right (off)");
  Choose("Notes", "Piano Roll");
  EXPECT_TRUE(arrangement.roll().isVisible());
  session.on_change = [] {};
}

TEST_F(CommandsTest, TheUsualKeysEditNotes) {
  session.on_change = [this] { arrangement.Refresh(); };
  arrangement.setSize(800, 400);
  const engine::Note first{0, 960, 60};
  session.Edit("a clip", [&](auto& song) {
    song.tracks[0].clips = {
        {.id = 2, .name = "", .length = 3840, .notes = std::vector<engine::Note>{first}}};
    song.tracks[0].places = {{2, 0, 3840}};
  });
  const auto& roll = arrangement.roll();
  const auto written = [&] { return *session.song().tracks[0].clips[0].notes; };
  const auto chosen = [&] {
    return roll.chosen().empty() ? engine::Note{} : *roll.chosen().begin();
  };
  const auto edits = [&](const char* name) { return session.undoes() == name; };
  arrangement.roll().Open({1, {2, 0, 3840}});
  Press('a');
  Press('c');
  EXPECT_TRUE(edits("a clip"));
  Press('d');
  EXPECT_TRUE(edits("Duplicate Notes"));
  EXPECT_EQ(chosen(), (engine::Note{960, 960, 60}));
  Press('x');
  EXPECT_TRUE(edits("Cut Notes"));
  EXPECT_EQ(written(), (std::vector<engine::Note>{first}));
  transport.GoTo(1920);
  Press('v');
  EXPECT_EQ(chosen(), (engine::Note{1920, 960, 60}));
  constexpr int kShift = juce::ModifierKeys::shiftModifier;
  Press(juce::KeyPress::upKey, 0);
  EXPECT_EQ(chosen().key, 61);
  Press(juce::KeyPress::downKey, kShift);
  EXPECT_EQ(chosen().key, 49);
  Press(juce::KeyPress::downKey, 0);
  Press(juce::KeyPress::upKey, kShift);
  EXPECT_EQ(chosen().key, 60);
  Press(juce::KeyPress::rightKey, 0);
  EXPECT_EQ(chosen().start, 1920 + 240);
  Press(juce::KeyPress::leftKey, 0);
  EXPECT_EQ(chosen().start, 1920);
  Press(juce::KeyPress::escapeKey, 0);
  EXPECT_TRUE(roll.chosen().empty());
  // With none chosen, they are for whatever else has them.
  EXPECT_FALSE(commands.keys().keyPressed({juce::KeyPress::upKey, 0, 0}, &window));
  EXPECT_FALSE(commands.keys().keyPressed({juce::KeyPress::escapeKey, 0, 0}, &window));
  Press('b', 0);
  EXPECT_TRUE(roll.pencil());
  EXPECT_TRUE(Items("Notes").contains("Pencil (on)"));
  commands.keys().keyStateChanged(false, &window);
  Press('b', 0);
  EXPECT_FALSE(roll.pencil());
  arrangement.roll().Close();
  EXPECT_FALSE(commands.keys().keyPressed({'b', 0, 0}, &window));
  session.on_change = [] {};
}

TEST_F(CommandsTest, UndoSaysWhatItTakesBack) {
  const auto starts = [&](const char* with) { return Items("Edit").startsWith(with); };
  const auto name = [&] { return session.song().tracks[0].name; };
  EXPECT_EQ(Items("Edit"),
            "Undo (off), Redo (off), Cut (off), Copy (off), Paste (off), Duplicate (off), "
            "Delete (off), Select All (off), Select None (off), Split Clip at Playhead (off), Make "
            "Clip Unique (off), Bounce Clip to New Track (off)");
  session.Edit("renaming", [](auto& song) { song.tracks[0].name = "Lead"; });
  EXPECT_TRUE(starts("Undo renaming, Redo (off), "));
  Press('z');
  EXPECT_EQ(name(), "Track 1");
  EXPECT_TRUE(starts("Undo (off), Redo renaming, "));
  Press('z', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier);
  EXPECT_EQ(name(), "Lead");
}

TEST_F(CommandsTest, HasItsMenusInOrder) {
  EXPECT_EQ(commands.getMenuBarNames().joinIntoString(", "),
            "File, Edit, Track, Notes, Transport, View");
}

TEST_F(CommandsTest, TheViewMenuShowsTheMixer) {
  EXPECT_EQ(Items("View"), "Mixer, Full-Height Mixer (off), Zoom In, Zoom Out, Show Piano");
  Press('m', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier);
  EXPECT_EQ(arrangement.layout(), Layout::kBoth);
  EXPECT_EQ(Items("View"), "Mixer (on), Full-Height Mixer, Zoom In, Zoom Out, Show Piano");
  Choose("View", "Full-Height Mixer");
  EXPECT_EQ(arrangement.layout(), Layout::kMixer);
  EXPECT_EQ(Items("View"),
            "Mixer (on), Full-Height Mixer (on), Zoom In (off), Zoom Out (off), Show Piano");
  Choose("View", "Mixer");
  EXPECT_EQ(arrangement.layout(), Layout::kTracks);
}

TEST_F(CommandsTest, TheViewMenuShowsThePiano) {
  bool shown = false;
  commands.piano = [&] { return shown; };
  commands.on_piano = [&](bool on) { shown = on; };
  Choose("View", "Show Piano");
  EXPECT_TRUE(shown);
  EXPECT_TRUE(Items("View").endsWith("Show Piano (on)"));
  Choose("View", "Show Piano");
  EXPECT_FALSE(shown);
}

// As in the other menus of a Mac.
TEST_F(CommandsTest, EveryWordOfACommandStartsWithACapital) {
  const juce::StringArray small{"in", "as", "at", "into", "to"};
  for (const auto& menu : commands.getMenuBarNames())
    for (const auto& item : juce::StringArray::fromTokens(Items(menu), ",", {})) {
      const auto name = item.upToFirstOccurrenceOf("(", false, false).trim();
      for (const auto& word : juce::StringArray::fromTokens(name, " ", {}))
        EXPECT_TRUE(juce::CharacterFunctions::isUpperCase(word[0]) || small.contains(word)) << name;
    }
}

TEST_F(CommandsTest, OpensARecentSong) {
  const auto recent = [&] {
    std::vector<juce::PopupMenu::Item> items;
    const auto menu = commands.getMenuForIndex(0, "File");
    for (juce::PopupMenu::MenuItemIterator each(menu); each.next();)
      if (each.getItem().text == "Open Recent") {
        EXPECT_EQ(each.getItem().isEnabled, !files.recent().empty());
        for (juce::PopupMenu::MenuItemIterator one(*each.getItem().subMenu); one.next();)
          if (!one.getItem().isSeparator) items.push_back(one.getItem());
      }
    return items;
  };
  EXPECT_TRUE(recent().empty());
  dialogs.folder = song;
  Press('s');
  Press('n');
  files.SetRecent({other, song, home.getChildFile("b/Other.mqstudio")});
  const auto items = recent();
  ASSERT_EQ(items.size(), 4u);
  EXPECT_EQ(items[0].text, "Other (home)");  // As there are two of them.
  EXPECT_EQ(items[1].text, "Song");
  EXPECT_EQ(items[2].text, "Other (b)");
  EXPECT_EQ(items[3].text, "Clear List");
  items[1].action();
  for (int i = 0; i < 5; ++i) session.engine().Tick();
  EXPECT_EQ(session.folder(), song);
  items[3].action();
  EXPECT_TRUE(files.recent().empty());
}

TEST_F(CommandsTest, RenamesTheChosenTrack) {
  arrangement.setSize(900, 400);
  Choose("Track", "Rename Track...");
  auto* const head = arrangement.heads().findChildWithID("track 1");
  auto& name = dynamic_cast<juce::Label&>(*head->findChildWithID("name"));
  EXPECT_TRUE(name.isBeingEdited());
  name.hideEditor(true);
  session.DeleteTrack();
  EXPECT_TRUE(Items("Track").contains("Rename Track... (off)"));
}

}  // namespace
}  // namespace studio
