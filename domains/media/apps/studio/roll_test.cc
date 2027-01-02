#include "domains/media/apps/studio/roll.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace studio {
namespace {

using engine::Note;
using project::Place;

constexpr engine::Tick kBeat = engine::kTicksPerBeat, kBar = 4 * kBeat, kStep = kBeat / 4;
constexpr int kAlt = juce::ModifierKeys::altModifier, kShift = juce::ModifierKeys::shiftModifier;

class RollTest : public ::testing::Test {
 protected:
  RollTest() {
    roll.setLookAndFeel(&look);
    session.on_change = [this] { roll.Refresh(); };
    roll.setSize(Roll::kPiano + 960, Roll::kTop + 24 * Roll::kKey);
    session.Edit("a riff", [](auto& song) {
      song.tracks.push_back({.name = "Other", .instrument = {}, .id = 2});
      song.tracks[0].clips = {{.id = 9,
                               .name = "Riff",
                               .length = kBar,
                               .notes = std::vector<Note>{{0, kBeat, 60, 90}, {kBeat, kBeat, 64}}}};
      song.tracks[0].places = {{.clip = 9, .start = kBar, .length = kBar}};
    });
    roll.Open({1, {9, kBar, kBar}});
  }
  ~RollTest() override {
    session.on_change = [] {};
    roll.setLookAndFeel(nullptr);
  }

  juce::MouseEvent Event(juce::Point<int> at, juce::Point<int> from, int modifiers = 0,
                         int clicks = 1) {
    const auto now = juce::Time::getCurrentTime();
    if ((modifiers & juce::ModifierKeys::rightButtonModifier) == 0)
      modifiers |= juce::ModifierKeys::leftButtonModifier;
    return {juce::Desktop::getInstance().getMainMouseSource(),
            at.toFloat(),
            juce::ModifierKeys(modifiers),
            0.0f,
            0.0f,
            0.0f,
            0.0f,
            0.0f,
            &roll,
            &roll,
            now,
            from.toFloat(),
            now,
            clicks,
            at != from};
  }
  void Click(juce::Point<int> at, int modifiers = 0, int clicks = 1) {
    roll.mouseDown(Event(at, at, modifiers, clicks));
    roll.mouseUp(Event(at, at, modifiers, clicks));
  }
  void Drag(juce::Point<int> from, juce::Point<int> to, int modifiers = 0) {
    roll.mouseDown(Event(from, from, modifiers));
    roll.mouseDrag(Event(to, from, modifiers));
    roll.mouseUp(Event(to, from, modifiers));
  }
  // With a double-click, and the second held down until it is there.
  void Draw(juce::Point<int> from, juce::Point<int> to, int modifiers = 0) {
    Click(from, modifiers);
    roll.mouseDown(Event(from, from, modifiers, 2));
    if (to != from) roll.mouseDrag(Event(to, from, modifiers, 2));
    roll.mouseUp(Event(to, from, modifiers, 2));
  }
  void Draw(juce::Point<int> at) { Draw(at, at); }
  // Each that the menu there has, and whether it can be chosen.
  std::string Items(juce::Point<int> at) {
    const auto menu = roll.MenuAt(at);
    juce::StringArray items;
    for (juce::PopupMenu::MenuItemIterator each(menu); each.next();)
      if (const auto& item = each.getItem(); !item.isSeparator)
        items.add(item.text + (item.isEnabled ? "" : " (off)"));
    return items.joinIntoString(", ").toStdString();
  }
  void Pick(juce::Point<int> at, const juce::String& name) {
    const auto menu = roll.MenuAt(at);
    for (juce::PopupMenu::MenuItemIterator each(menu); each.next();)
      if (each.getItem().text == name) return each.getItem().action();
    ADD_FAILURE() << "no " << name;
  }
  // Just after a tick of the clip, in the middle of a key.
  juce::Point<int> At(double tick, int key) const {
    return {roll.XOf(static_cast<engine::Tick>(tick)) + 1, roll.YOf(key) + Roll::kKey / 2};
  }
  const project::Track& Track() const { return session.song().tracks[0]; }
  const std::vector<Note>& Written() const { return *Track().clips[0].notes; }
  void Write(const std::vector<Note>& notes) {
    session.Edit("writing", [&](auto& song) { song.tracks[0].clips[0].notes = notes; });
  }
  void Choose(const juce::String& grid) {
    const auto menu = roll.Grids();
    for (juce::PopupMenu::MenuItemIterator each(menu); each.next();)
      if (each.getItem().text == grid) return each.getItem().action();
    ADD_FAILURE() << "no " << grid;
  }
  audio::Key& KeyOf(const char* id) {
    auto* const key = dynamic_cast<audio::Key*>(roll.findChildWithID(id));
    EXPECT_NE(key, nullptr) << id;
    return *key;
  }
  juce::Image Shot() { return roll.createComponentSnapshot(roll.getLocalBounds()); }
  // Where they differ.
  static juce::Rectangle<int> Changed(const juce::Image& a, const juce::Image& b) {
    juce::Rectangle<int> area;
    for (int y = 0; y < a.getHeight(); ++y)
      for (int x = 0; x < a.getWidth(); ++x)
        if (a.getPixelAt(x, y) != b.getPixelAt(x, y)) area = area.getUnion({x, y, 1, 1});
    return area;
  }

  const Note low{0, kBeat, 60, 90}, high{kBeat, kBeat, 64};
  const juce::ScopedJuceInitialiser_GUI juce_;
  Session session{juce::File("/nonexistent/engine"),
                  juce::File(::testing::TempDir()).getChildFile("Untitled.mqstudio")};
  Transport transport{session};
  audio::look::LookAndFeel look{audio::look::kSlate};
  Roll roll{session, transport};
};

TEST_F(RollTest, ShowsAllOfAClipAroundItsNotes) {
  EXPECT_TRUE(roll.isVisible());
  EXPECT_EQ(roll.XOf(0), Roll::kPiano);
  EXPECT_LT(roll.XOf(kBar), roll.getWidth());
  EXPECT_GT(roll.XOf(kBar), roll.getWidth() / 3);
  const int middle = (Roll::kTop + roll.getHeight()) / 2;
  EXPECT_NEAR(roll.YOf(62), middle, Roll::kKey);
  Write({});
  roll.Open({1, {9, kBar, kBar}});
  EXPECT_NEAR(roll.YOf(60), middle, Roll::kKey);  // Middle C.
}

TEST_F(RollTest, ADoubleClickAddsANoteOfOneStep) {
  Draw(At(2 * kBeat + 1.6 * kStep, 67));  // In the step that it is on, not the nearest.
  const Note drawn{2 * kBeat + kStep, kStep, 67};
  EXPECT_EQ(Written(), (std::vector<Note>{low, high, drawn}));
  EXPECT_EQ(session.undoes(), "Add Note");
  EXPECT_EQ(roll.chosen(), (Roll::Notes{drawn}));
  session.Undo();
  EXPECT_EQ(Written(), (std::vector<Note>{low, high}));
  EXPECT_TRUE(roll.chosen().empty());
}

TEST_F(RollTest, ADragFromTheSecondClickDrawsALongerOne) {
  Draw(At(2 * kBeat, 50), At(3 * kBeat + 0.4 * kStep, 55));
  EXPECT_EQ(Written().back(), (Note{2 * kBeat, kBeat, 50}));
  Draw(At(3 * kBeat, 50), At(kBeat, 50));  // Never shorter than a step.
  EXPECT_EQ(Written().back(), (Note{3 * kBeat, kStep, 50}));
}

TEST_F(RollTest, ThePluginsInItsHeaderAreLikeTheKeysBesideThem) {
  auto& key = KeyOf("cursor");
  for (const char* const id : {"instrument", "effects"}) {
    auto& slot = *roll.findChildWithID(id);
    EXPECT_EQ(slot.getHeight(), key.getHeight()) << id;
    EXPECT_EQ(slot.getY(), key.getY()) << id;
  }
  auto& slot = dynamic_cast<Device&>(*roll.findChildWithID("instrument"));
  slot.Show("Moono", true, false);
  const auto shot = slot.createComponentSnapshot(slot.getLocalBounds(), false, 1.0f);
  const int middle = slot.getWidth() / 2;
  for (const int y : {0, shot.getHeight() - 1})
    EXPECT_EQ(shot.getPixelAt(middle, y), look.theme().key) << y;
}

TEST_F(RollTest, ThePencilDrawsWithOneClick) {
  roll.SetPencil(true);
  Click(At(2 * kBeat + 1.6 * kStep, 67));
  const Note drawn{2 * kBeat + kStep, kStep, 67};
  EXPECT_EQ(Written(), (std::vector<Note>{low, high, drawn}));
  Drag(At(2 * kBeat, 50), At(3 * kBeat + 0.4 * kStep, 55));
  EXPECT_EQ(Written().size(), 4u);
  EXPECT_EQ(Written()[2], (Note{2 * kBeat, kBeat, 50}));
  Click(At(3 * kBeat, 50), 0, 2);  // As fast as the next of two.
  EXPECT_EQ(Written().size(), 5u);
  roll.SetPencil(false);
  Click(At(3 * kBeat, 40));
  EXPECT_EQ(Written().size(), 5u);
}

TEST_F(RollTest, ThePencilMovesAndStretchesWhatIsThere) {
  roll.SetPencil(true);
  Click(At(1.5 * kBeat, 64));
  EXPECT_EQ(roll.chosen(), (Roll::Notes{high}));
  Drag(At(1.5 * kBeat, 64), At(2.5 * kBeat, 60));
  EXPECT_EQ(Written(), (std::vector<Note>{low, {2 * kBeat, kBeat, 60}}));
  const juce::Point end{roll.XOf(3 * kBeat) - 3, At(0, 60).y};
  Drag(end, end.translated(roll.XOf(kStep) - roll.XOf(0), 0));
  EXPECT_EQ(Written()[1].length, kBeat + kStep);
}

TEST_F(RollTest, ThePencilStillDragsAroundNotesWithShift) {
  roll.SetPencil(true);
  Drag(At(0.5 * kBeat, 66), At(1.5 * kBeat, 58), juce::ModifierKeys::shiftModifier);
  EXPECT_EQ(roll.chosen(), (Roll::Notes{low, high}));
  EXPECT_EQ(Written(), (std::vector<Note>{low, high}));
}

TEST_F(RollTest, ItsKeysShowWhichToolIsInTheHand) {
  auto &cursor = KeyOf("cursor"), &pencil = KeyOf("pencil");
  EXPECT_TRUE(cursor.getToggleState());
  EXPECT_FALSE(pencil.getToggleState());
  EXPECT_EQ(cursor.getRight(), pencil.getX());
  const auto at = At(2 * kBeat, 67), on = At(1.5 * kBeat, 64);
  const auto pointer = [&](juce::Point<int> to) {
    roll.mouseMove(Event(to, to));
    return roll.getMouseCursor();
  };
  const juce::MouseCursor arrow;
  EXPECT_EQ(pointer(at), arrow);
  pencil.onClick();
  EXPECT_TRUE(roll.pencil());
  EXPECT_FALSE(cursor.getToggleState());
  EXPECT_TRUE(pencil.getToggleState());
  EXPECT_NE(roll.getMouseCursor(), arrow);  // At once.
  EXPECT_NE(pointer(at), arrow);
  EXPECT_EQ(pointer(on), arrow);
  EXPECT_EQ(pointer({at.x, Roll::kHeader / 2}), arrow);
  pencil.onClick();  // Not back.
  EXPECT_TRUE(roll.pencil());
  roll.Close();
  roll.Open({1, {9, kBar, kBar}});
  EXPECT_TRUE(roll.pencil());
  cursor.onClick();
  EXPECT_FALSE(roll.pencil());
}

TEST_F(RollTest, NotesHaveTheColourOfTheirTrackAndAnEdgeIfChosen) {
  roll.ChooseNone();
  const auto at = At(0.5 * kBeat, 60);
  const auto& theme = look.theme();
  EXPECT_EQ(Shot().getPixelAt(at.x, at.y), theme.caps[0]);
  Click(at);
  const auto shot = Shot();
  EXPECT_EQ(shot.getPixelAt(at.x, at.y), theme.ink);
  EXPECT_EQ(shot.getPixelAt(at.x, roll.YOf(60)), theme.blue);
}

TEST_F(RollTest, NotesStayInOrder) {
  Draw(At(kStep, 70));
  EXPECT_EQ(Written(), (std::vector<Note>{low, {kStep, kStep, 70}, high}));
}

TEST_F(RollTest, ADragMovesANoteInTimeAndPitch) {
  Drag(At(1.5 * kBeat, 64), At(2.5 * kBeat + 0.3 * kStep, 60));
  EXPECT_EQ(Written(), (std::vector<Note>{low, {2 * kBeat, kBeat, 60}}));
  EXPECT_EQ(session.undoes(), "Move Notes");
  Drag(At(2.5 * kBeat, 60), At(-9 * kBeat, 200));
  EXPECT_EQ(Written()[0], low);
  EXPECT_EQ(Written()[1], (Note{0, kBeat, 127}));
}

TEST_F(RollTest, AMovedNoteLandsOnTheGrid) {
  Write({{100, kBeat, 60}});
  const auto from = At(kBeat / 2, 60);
  Drag(from, from.translated(roll.XOf(kStep) - roll.XOf(0), 0));
  EXPECT_EQ(Written()[0].start, kStep);
  const auto now = At(kBeat, 60), to = now.translated(5, 0);
  roll.mouseDown(Event(now, now));
  roll.mouseDrag(Event(to, now, kAlt));  // Or anywhere.
  roll.mouseUp(Event(to, now, kAlt));
  EXPECT_NE(Written()[0].start % kStep, 0);
  EXPECT_GT(Written()[0].start, kStep);
}

TEST_F(RollTest, ANoteThatChangesOnlyItsKeyKeepsItsTime) {
  Write({{100, kBeat, 60}});
  Drag(At(kBeat / 2, 60), At(kBeat / 2, 65));
  EXPECT_EQ(Written(), (std::vector<Note>{{100, kBeat, 65}}));
}

TEST_F(RollTest, ThoseThatAreChosenMoveTogether) {
  roll.ChooseAll();
  EXPECT_EQ(roll.chosen(), (Roll::Notes{low, high}));
  Drag(At(1.5 * kBeat, 64), At(2.5 * kBeat, 66));
  const Note a{kBeat, kBeat, 62, 90}, b{2 * kBeat, kBeat, 66};
  EXPECT_EQ(Written(), (std::vector<Note>{a, b}));
  EXPECT_EQ(roll.chosen(), (Roll::Notes{a, b}));
  Drag(At(2.5 * kBeat, 66), At(-9 * kBeat, 200));  // As far as all of them can.
  EXPECT_EQ(Written(), (std::vector<Note>{{0, kBeat, 123, 90}, {kBeat, kBeat, 127}}));
}

TEST_F(RollTest, TheEndOfANoteStretchesIt) {
  const auto end = At(kBeat, 60).translated(-4, 0);
  Drag(end, end.translated(roll.XOf(2 * kStep) - roll.XOf(0), 30));
  EXPECT_EQ(Written()[0], (Note{0, kBeat + 2 * kStep, 60, 90}));
  EXPECT_EQ(session.undoes(), "Resize Notes");
  const auto now = At(kBeat + 2 * kStep, 60).translated(-4, 0);
  Drag(now, now.translated(-900, 0));
  EXPECT_EQ(Written()[0].length, kStep);
  const auto last = At(kStep, 60).translated(-4, 0);
  Drag(last, last.translated(-900, 0), kAlt);
  EXPECT_EQ(Written()[0].length, Roll::kShortest);
}

TEST_F(RollTest, TheEndOfANoteThatIsDraggedStraightDownStays) {
  Write({{0, kBeat + 100, 60}});
  const auto end = At(kBeat + 100, 60).translated(-4, 0);
  Drag(end, end.translated(0, 30));
  EXPECT_EQ(session.undoes(), "writing");
}

TEST_F(RollTest, AShakyClickOnlyChooses) {
  Write({{100, kBeat, 60}, high});
  roll.ChooseAll();
  Drag(At(kBeat / 2, 60), At(kBeat / 2, 60).translated(3, 0));
  EXPECT_EQ(roll.chosen(), (Roll::Notes{{100, kBeat, 60}}));
  EXPECT_EQ(session.undoes(), "writing");
}

TEST_F(RollTest, ShiftChoosesMoreOrFewer) {
  Click(At(10, 60));
  Click(At(kBeat + 10, 64), kShift);
  EXPECT_EQ(roll.chosen(), (Roll::Notes{low, high}));
  Click(At(10, 60), kShift);
  EXPECT_EQ(roll.chosen(), (Roll::Notes{high}));
  EXPECT_EQ(session.undoes(), "a riff");
}

TEST_F(RollTest, ShiftDragsAroundNotesToChooseThem) {
  Write({low, high, {2 * kBeat, kBeat, 70}});
  Drag(At(2.5 * kBeat, 58), At(0.5 * kBeat, 66), kShift);
  EXPECT_EQ(roll.chosen(), (Roll::Notes{low, high}));
  Drag(At(2.5 * kBeat, 72), At(2.6 * kBeat, 69), kShift);  // As well.
  EXPECT_EQ(roll.chosen().size(), 3u);
  EXPECT_EQ(session.undoes(), "writing");
}

TEST_F(RollTest, ADragOverNothingChoosesOnlyWhatIsInside) {
  const Note other{2 * kBeat, kBeat, 70};
  Write({low, high, other});
  Click(At(2.5 * kBeat, 70));
  Drag(At(2.5 * kBeat, 58), At(0.5 * kBeat, 66));
  EXPECT_EQ(roll.chosen(), (Roll::Notes{low, high}));
  Click(At(3.5 * kBeat, 50));
  EXPECT_TRUE(roll.chosen().empty());
  EXPECT_EQ(session.undoes(), "writing");  // None of it draws.
}

TEST_F(RollTest, ADragPastTheEdgeChoosesNoneThatIsOutOfSight) {
  const Note below{kBeat, kBeat, 10};
  Write({high, below});
  const auto from = At(3 * kBeat, 66);
  ASSERT_GT(roll.YOf(below.key), roll.getHeight());
  Drag(from, {roll.XOf(0) + 5, roll.YOf(below.key) + 100});
  EXPECT_EQ(roll.chosen(), (Roll::Notes{high}));
}

TEST_F(RollTest, UndoingAMoveChoosesWhatWasMoved) {
  Click(At(10, 60));
  roll.Nudge(0, 1);
  roll.Nudge(0, 1);
  session.Undo();
  EXPECT_EQ(roll.chosen(), (Roll::Notes{low}));
  Drag(At(10, 60), At(10 + 2 * kBeat, 60));
  session.Undo();
  EXPECT_EQ(roll.chosen(), (Roll::Notes{low}));
  const Note a{0, kStep, 60}, b{kStep, kStep, 60};  // Where one goes, the other was.
  Write({a, b});
  roll.ChooseAll();
  roll.Nudge(1, 0);
  session.Undo();
  EXPECT_EQ(roll.chosen(), (Roll::Notes{a, b}));
  roll.Nudge(1, 0);
  Click(At(kStep + 10, 60));  // Only one of them, which is there after Undo too.
  session.Undo();
  EXPECT_EQ(roll.chosen(), (Roll::Notes{b}));
}

TEST_F(RollTest, ChoosesNothingAgain) {
  roll.ChooseAll();
  roll.ChooseNone();
  EXPECT_TRUE(roll.chosen().empty());
  EXPECT_EQ(Written().size(), 2u);
}

TEST_F(RollTest, PastesAtTheLineAndChoosesWhatItPastes) {
  roll.Copy();
  EXPECT_FALSE(roll.can_paste());  // Nothing was chosen.
  roll.Paste();
  EXPECT_EQ(session.undoes(), "a riff");
  roll.ChooseAll();
  roll.Copy();
  EXPECT_EQ(session.undoes(), "a riff");
  ASSERT_TRUE(roll.can_paste());
  transport.GoTo(kBar + 2 * kBeat + 10);
  roll.Paste();
  const Note a{2 * kBeat, kBeat, 60, 90}, b{3 * kBeat, kBeat, 64};
  EXPECT_EQ(Written(), (std::vector<Note>{low, high, a, b}));
  EXPECT_EQ(roll.chosen(), (Roll::Notes{a, b}));
  EXPECT_EQ(session.undoes(), "Paste Notes");
  session.Undo();
  EXPECT_EQ(Written(), (std::vector<Note>{low, high}));
}

TEST_F(RollTest, PastesAtTheStartOfAClipThatTheLineIsNotOn) {
  Click(At(1.5 * kBeat, 64));
  roll.Cut();
  EXPECT_EQ(Written(), (std::vector<Note>{low}));
  EXPECT_EQ(session.undoes(), "Cut Notes");
  roll.Paste();
  EXPECT_EQ(Written(), (std::vector<Note>{low, {0, kBeat, 64}}));
  // Where it is heard from, and where the line is on a repeat.
  session.Edit("a part", [](auto& song) { song.tracks[0].places[0] = {9, kBar, kBar, kBeat}; });
  Write({});
  roll.Paste();
  EXPECT_EQ(Written(), (std::vector<Note>{{kBeat, kBeat, 64}}));
  session.Edit("repeating", [](auto& song) { song.tracks[0].places[0] = {9, kBar, 2 * kBar}; });
  Write({});
  transport.GoTo(2 * kBar + 2 * kBeat);
  roll.Paste();
  EXPECT_EQ(Written(), (std::vector<Note>{{2 * kBeat, kBeat, 64}}));
}

// A little before the beat is a feel, and stays so.
TEST_F(RollTest, WhatIsPastedIsAsFarFromTheGridAsItWas) {
  Write({{kBeat - 20, 300, 60}, {2 * kBeat + 30, 300, 62}});
  roll.ChooseAll();
  roll.Copy();
  Write({});
  transport.GoTo(kBar + 2 * kBeat);
  roll.Paste();
  EXPECT_EQ(Written(), (std::vector<Note>{{2 * kBeat - 20, 300, 60}, {3 * kBeat + 30, 300, 62}}));
  Write({});
  transport.GoTo(kBar);  // Unless there is nothing before it.
  roll.Paste();
  EXPECT_EQ(Written(), (std::vector<Note>{{0, 300, 60}, {kBeat + 50, 300, 62}}));
}

TEST_F(RollTest, PastesIntoAnotherClip) {
  session.Edit("another", [](auto& song) {
    song.tracks[1].clips = {{.id = 10, .name = "", .length = kBar}};
    song.tracks[1].places = {{10, 0, kBar}};
  });
  roll.ChooseAll();
  roll.Copy();
  roll.Close();
  EXPECT_FALSE(roll.can_paste());
  roll.Open({2, {10, 0, kBar}});
  roll.Paste();
  EXPECT_EQ(*session.song().tracks[1].clips[0].notes, (std::vector<Note>{low, high}));
}

TEST_F(RollTest, WhatIsPastedPastTheEndMakesTheClipLonger) {
  roll.ChooseAll();
  roll.Copy();
  transport.GoTo(kBar + 3 * kBeat);
  roll.Paste();
  EXPECT_EQ(Written().back(), (Note{kBar, kBeat, 64}));
  EXPECT_EQ(Track().clips[0].length, 2 * kBar);
}

TEST_F(RollTest, LeavesOutWhatWouldBePastAnEndThatStays) {
  session.Edit("repeating", [](auto& song) { song.tracks[0].places[0].length = 2 * kBar; });
  roll.ChooseAll();
  roll.Copy();
  transport.GoTo(kBar + 3 * kBeat);
  roll.Paste();
  EXPECT_EQ(Written(), (std::vector<Note>{low, high, {3 * kBeat, kBeat, 60, 90}}));
  roll.Duplicate();  // None of it has room.
  EXPECT_EQ(Written().size(), 3u);
  EXPECT_EQ(roll.chosen().size(), 1u);
}

// As two of the same sound like one.
TEST_F(RollTest, WhatIsPastedOverItselfChangesNothing) {
  roll.ChooseAll();
  roll.Copy();
  transport.GoTo(kBar);
  roll.Paste();
  EXPECT_EQ(Written(), (std::vector<Note>{low, high}));
  EXPECT_EQ(session.undoes(), "a riff");
  Write({{0, kBeat, 60}, {0, kBeat, 64}});
  Click(At(10, 60));  // One of a chord.
  roll.Copy();
  roll.Paste();
  EXPECT_EQ(session.undoes(), "writing");
}

// Which is where the line is heard, as soon as it gets there.
TEST_F(RollTest, PastesAtTheStartWhenAClipIsAboutToGoRound) {
  session.Edit("repeating", [](auto& song) { song.tracks[0].places[0].length = 2 * kBar; });
  Click(At(1.5 * kBeat, 64));
  roll.Cut();
  transport.GoTo(2 * kBar - 20);
  roll.Paste();
  EXPECT_EQ(roll.chosen(), (Roll::Notes{{0, kBeat, 64}}));
}

TEST_F(RollTest, ADuplicateComesRightAfterAndSoDoesTheNext) {
  roll.Duplicate();
  EXPECT_EQ(session.undoes(), "a riff");
  roll.ChooseAll();
  roll.Duplicate();
  const Note a{2 * kBeat, kBeat, 60, 90}, b{3 * kBeat, kBeat, 64};
  EXPECT_EQ(Written(), (std::vector<Note>{low, high, a, b}));
  EXPECT_EQ(roll.chosen(), (Roll::Notes{a, b}));
  EXPECT_EQ(session.undoes(), "Duplicate Notes");
  roll.Duplicate();
  EXPECT_EQ(Written().size(), 6u);
  EXPECT_EQ(Written().back().start, kBar + kBeat);
  EXPECT_EQ(Track().clips[0].length, 2 * kBar);
}

// Few that are played end where the next begins.
TEST_F(RollTest, ADuplicateKeepsToTheGrid) {
  Write({{20, kBeat - 100, 60}, {kBeat - 10, kBeat - 60, 62}});
  roll.ChooseAll();
  roll.Duplicate();
  ASSERT_EQ(Written().size(), 4u);
  EXPECT_EQ(Written()[2], (Note{2 * kBeat + 20, kBeat - 100, 60}));
  Write({{0, 30, 60}});  // At least a step.
  roll.ChooseAll();
  roll.Duplicate();
  ASSERT_EQ(Written().size(), 2u);
  EXPECT_EQ(Written()[1], (Note{kStep, 30, 60}));
  Choose("1/8T");
  Write({{0, 30, 60}});
  roll.ChooseAll();
  roll.Duplicate();
  EXPECT_EQ(Written().back(), (Note{kBeat / 3, 30, 60}));
}

TEST_F(RollTest, ADuplicateOfShortNotesIsAfterTheLastOfThem) {
  Write({{0, 100, 60}, {kBeat, 100, 60}});
  roll.ChooseAll();
  roll.Duplicate();
  const Note a{kBeat + kStep, 100, 60}, b{2 * kBeat + kStep, 100, 60};
  EXPECT_EQ(Written(), (std::vector<Note>{{0, 100, 60}, {kBeat, 100, 60}, a, b}));
}

TEST_F(RollTest, ShowsWhatItPastesOrDuplicates) {
  roll.ChooseAll();
  for (int i = 0; i < 12; ++i) {
    roll.Duplicate();
    ASSERT_EQ(roll.chosen().size(), 2u);
    const auto last = *roll.chosen().rbegin();
    ASSERT_LE(roll.XOf(last.start + last.length), roll.getWidth()) << i;
    ASSERT_GE(roll.XOf(roll.chosen().begin()->start), Roll::kPiano) << i;
  }
  roll.ChooseAll();  // Which is more than there is room for.
  const int left = roll.XOf(0);
  for (int i = 0; i < 4; ++i) roll.Nudge(0, 12);
  EXPECT_EQ(roll.XOf(0), left);
  EXPECT_GE(roll.YOf(64 + 48), Roll::kTop);
}

TEST_F(RollTest, AltDragsACopy) {
  const auto from = At(1.5 * kBeat, 64), to = At(2.5 * kBeat + 0.3 * kStep, 66);
  const auto before = Shot();
  roll.mouseDown(Event(from, from, kAlt));
  roll.mouseDrag(Event(to, from, kAlt));
  const juce::Point<int> there{roll.XOf(kBeat) + 5, roll.YOf(64) + 5};
  EXPECT_EQ(Shot().getPixelAt(there.x, there.y), before.getPixelAt(there.x, there.y));
  roll.mouseUp(Event(to, from, kAlt));
  const Note copy{2 * kBeat, kBeat, 66};  // On the grid, as Alt is for the copy.
  EXPECT_EQ(Written(), (std::vector<Note>{low, high, copy}));
  EXPECT_EQ(roll.chosen(), (Roll::Notes{copy}));
  EXPECT_EQ(session.undoes(), "Copy Notes");
}

TEST_F(RollTest, ACopyThatIsDraggedPastTheEndMakesTheClipLonger) {
  Drag(At(1.5 * kBeat, 64), At(kBar + 1.5 * kBeat, 64), kAlt);
  EXPECT_EQ(Written(), (std::vector<Note>{low, high, {kBar + kBeat, kBeat, 64}}));
  EXPECT_EQ(Track().clips[0].length, 2 * kBar);
}

#if !JUCE_MAC
// As the desktop may keep Alt for its windows.
TEST_F(RollTest, CtrlDragsACopyToo) {
  Drag(At(1.5 * kBeat, 64), At(2.5 * kBeat, 66), juce::ModifierKeys::ctrlModifier);
  EXPECT_EQ(Written(), (std::vector<Note>{low, high, {2 * kBeat, kBeat, 66}}));
}
#endif

TEST_F(RollTest, AltPressedAgainTakesACopyOffTheGrid) {
  const auto from = At(1.5 * kBeat, 64), to = from.translated(45, 0);
  roll.mouseDown(Event(from, from, kAlt));
  roll.mouseDrag(Event(to, from));
  roll.mouseDrag(Event(to, from, kAlt));
  roll.mouseUp(Event(to, from, kAlt));
  ASSERT_EQ(Written().size(), 3u);
  EXPECT_NE(Written().back().start % kStep, 0);
}

TEST_F(RollTest, ACopyThatGoesNowhereIsNone) {
  const auto from = At(1.5 * kBeat, 64);
  Drag(from, from, kAlt);
  EXPECT_EQ(Written().size(), 2u);
  roll.mouseDown(Event(from, from, kAlt));
  roll.mouseDrag(Event(from.translated(200, 0), from, kAlt));
  roll.mouseDrag(Event(from, from, kAlt));
  roll.mouseUp(Event(from, from, kAlt));
  EXPECT_EQ(Written(), (std::vector<Note>{low, high}));
  EXPECT_EQ(session.undoes(), "a riff");
}

TEST_F(RollTest, NudgesByAStepOrAKey) {
  roll.Nudge(1, 0);
  EXPECT_EQ(session.undoes(), "a riff");  // None is chosen.
  roll.ChooseAll();
  roll.Nudge(1, 0);
  EXPECT_EQ(Written(), (std::vector<Note>{{kStep, kBeat, 60, 90}, {kBeat + kStep, kBeat, 64}}));
  roll.Nudge(-1, 0);
  roll.Nudge(-1, 0);  // No further than the start.
  EXPECT_EQ(Written(), (std::vector<Note>{low, high}));
  roll.Nudge(0, 12);
  EXPECT_EQ(Written()[1].key, 76);
  EXPECT_EQ(session.undoes(), "Move Notes");
  Write({{0, kBeat, 100}, {0, kBeat, 120}});
  roll.ChooseAll();
  roll.Nudge(0, 12);  // Or it would be another chord, or another note.
  EXPECT_EQ(Written()[1].key, 120);
  roll.Nudge(0, 7);
  EXPECT_EQ(Written()[0].key, 107);
  EXPECT_EQ(Written()[1].key, 127);
  Write({{0, kBeat, 5}, {0, kBeat, 20}});
  roll.ChooseAll();
  roll.Nudge(0, -12);
  EXPECT_EQ(Written()[0].key, 5);
  roll.Nudge(0, -5);
  EXPECT_EQ(Written()[0].key, 0);
  EXPECT_EQ(Written()[1].key, 15);
  Choose("1/8T");
  roll.ChooseAll();
  roll.Nudge(1, 0);
  EXPECT_EQ(Written()[0].start, kBeat / 3);
}

// As when a key is held down.
TEST_F(RollTest, NudgesInARowAreOneStepToUndo) {
  roll.ChooseAll();
  for (int i = 0; i < 300; ++i) roll.Nudge(0, i % 2 == 0 ? 1 : -1);
  roll.Nudge(1, 0);
  session.Undo();
  EXPECT_EQ(Written(), (std::vector<Note>{low, high}));
  EXPECT_EQ(session.undoes(), "a riff");
  Click(At(10, 60));
  roll.Nudge(0, 1);
  Click(At(kBeat + 10, 64));
  roll.Nudge(0, 1);
  session.Undo();  // Of other notes, another.
  EXPECT_EQ(Written(), (std::vector<Note>{{0, kBeat, 61, 90}, high}));
}

TEST_F(RollTest, ANoteThatIsNudgedPastItsLikeLeavesItThere) {
  const Note a{0, kStep, 60}, b{kStep, kStep, 60}, c{2 * kStep, kStep, 60}, d{3 * kStep, kStep, 60};
  Write({a, b, c});
  Click(At(10, 60));
  roll.Nudge(1, 0);
  EXPECT_EQ(Written(), (std::vector<Note>{b, c}));
  roll.Nudge(1, 0);
  EXPECT_EQ(Written(), (std::vector<Note>{b, c}));
  roll.Nudge(1, 0);
  EXPECT_EQ(Written(), (std::vector<Note>{b, c, d}));
  EXPECT_EQ(roll.chosen(), (Roll::Notes{d}));
  for (int i = 0; i < 3; ++i) roll.Nudge(-1, 0);
  EXPECT_EQ(Written(), (std::vector<Note>{a, b, c}));
  // But what was undone since is not put back as well.
  roll.Nudge(1, 0);
  session.Undo();
  Click(At(kStep + 10, 60));
  roll.Nudge(0, 1);
  EXPECT_EQ(Written().size(), 3u);
}

TEST_F(RollTest, ATailPastTheEndOfANudgedNoteOrACopyDoesNot) {
  Write({{3 * kBeat, kBeat, 64}});
  roll.ChooseAll();
  roll.Nudge(1, 0);
  EXPECT_EQ(Track().clips[0].length, kBar);
  const auto from = At(3.5 * kBeat, 64);
  Drag(from, from.translated(0, -40), kAlt);
  EXPECT_EQ(Written().size(), 2u);
  EXPECT_EQ(Track().clips[0].length, kBar);
  roll.Copy();
  transport.GoTo(kBar + 3 * kBeat + 2 * kStep);
  roll.Paste();
  EXPECT_EQ(Written().size(), 3u);
  EXPECT_EQ(Track().clips[0].length, kBar);
}

TEST_F(RollTest, ANudgeKeepsNotesInAClipThatCannotGrow) {
  session.Edit("repeating", [](auto& song) { song.tracks[0].places[0].length = 2 * kBar; });
  Write({{kBar - kStep, kStep, 60}});
  roll.ChooseAll();
  roll.Nudge(1, 0);
  EXPECT_EQ(Written()[0].start, kBar - kStep);
  session.Edit("once", [](auto& song) { song.tracks[0].places[0].length = kBar; });
  roll.ChooseAll();
  roll.Nudge(1, 0);
  EXPECT_EQ(Written()[0].start, kBar);
  EXPECT_EQ(Track().clips[0].length, 2 * kBar);
}

TEST_F(RollTest, ARightClickHasAMenu) {
  const auto empty = At(3 * kBeat, 50), note = At(0.5 * kBeat, 60);
  EXPECT_EQ(Items(empty),
            "Add Note, Cut (off), Copy (off), Paste (off), Duplicate (off), Delete (off), "
            "Select All, Select None (off), Quantize");
  EXPECT_EQ(Items(note),
            "Cut, Copy, Paste (off), Duplicate, Delete, Select All, Select None, Quantize");
  EXPECT_EQ(roll.chosen(), (Roll::Notes{low}));
  roll.ChooseAll();
  Pick(note, "Copy");  // Of all, as it is one of them.
  EXPECT_EQ(roll.chosen().size(), 2u);
  Pick(note, "Delete");
  EXPECT_TRUE(Written().empty());
  Pick(empty, "Paste");
  EXPECT_EQ(Written(), (std::vector<Note>{low, high}));
  Pick(empty, "Add Note");
  EXPECT_EQ(Written().back(), (Note{3 * kBeat, kStep, 50}));
  int shown = 0;
  roll.show = [&](const juce::PopupMenu&, juce::Component*) { ++shown; };
  Click(note, juce::ModifierKeys::rightButtonModifier);
  Click({10, Roll::kTop + 30}, juce::ModifierKeys::rightButtonModifier);  // A key of the piano.
  Click({200, Roll::kHeader + 3}, juce::ModifierKeys::rightButtonModifier);
  EXPECT_EQ(shown, 1);
}

TEST_F(RollTest, TheMenuDoesWhatItSays) {
  const auto empty = At(3 * kBeat, 50);
  Pick(empty, "Select All");
  EXPECT_EQ(roll.chosen().size(), 2u);
  Pick(empty, "Duplicate");
  EXPECT_EQ(session.undoes(), "Duplicate Notes");
  Pick(empty, "Cut");
  EXPECT_EQ(session.undoes(), "Cut Notes");
  Write({{20, 100, 60}});
  Pick(empty, "Quantize");
  EXPECT_EQ(Written()[0].start, 0);
  Write({});
  EXPECT_EQ(Items(empty),
            "Add Note, Cut (off), Copy (off), Paste, Duplicate (off), Delete (off), "
            "Select All (off), Select None (off), Quantize (off)");
  session.Edit("repeating", [](auto& song) { song.tracks[0].places[0].length = 2 * kBar; });
  EXPECT_TRUE(Items(At(kBar + kBeat, 50)).starts_with("Add Note (off)"));
  const auto menu = roll.MenuAt(empty);
  juce::PopupMenu::MenuItemIterator first(menu);
  ASSERT_TRUE(first.next());
  roll.Close();
  first.getItem().action();
  EXPECT_TRUE(Written().empty());
}

TEST_F(RollTest, ARightClickOnlyOpensIt) {
  roll.show = [](const juce::PopupMenu&, juce::Component*) {};
  roll.ChooseAll();
  constexpr int kRight = juce::ModifierKeys::rightButtonModifier;
  Click(At(3 * kBeat, 50), kRight);
  EXPECT_EQ(roll.chosen().size(), 2u);
  Drag(At(0.5 * kBeat, 60), At(2.5 * kBeat, 60), kRight);
  EXPECT_EQ(session.undoes(), "a riff");
}

TEST_F(RollTest, SaysHowToAddTheFirstNote) {
  // In the middle of it.
  const auto lit = [&] {
    const auto image = Shot();
    const int middle = (Roll::kTop + roll.getHeight()) / 2;
    int count = 0;
    for (int x = Roll::kPiano; x < image.getWidth(); ++x)
      for (int y = middle - 8; y < middle + 8; ++y)
        count += image.getPixelAt(x, y).getBrightness() > 0.5f;
    return count;
  };
  Write({});
  const auto words = Shot();
  Write({{0, kBeat, 70}});
  const auto drawn = Changed(words, Shot()).withTop(roll.YOf(66));
  EXPECT_LT(drawn.getRight(), roll.XOf(kBar));  // All within the clip.
  const int without = lit();
  Write({});
  EXPECT_GT(lit(), without + 100);
  Draw(At(kBeat, 70));
  EXPECT_EQ(lit(), without);
}

TEST_F(RollTest, DeletesWhatIsChosen) {
  roll.Delete();
  EXPECT_EQ(session.undoes(), "a riff");
  Click(At(10, 60));
  roll.Delete();
  EXPECT_EQ(Written(), (std::vector<Note>{high}));
  EXPECT_EQ(session.undoes(), "Delete Notes");
  EXPECT_TRUE(roll.chosen().empty());
}

TEST_F(RollTest, TheTopOneOfTwoIsTheOneToClick) {
  Write({{0, kBeat, 60}, {kStep, kBeat, 60}});
  Click(At(kBeat / 2, 60));
  EXPECT_EQ(roll.chosen(), (Roll::Notes{{kStep, kBeat, 60}}));
}

TEST_F(RollTest, QuantizesWhatIsChosenOrAll) {
  const Note early{kStep - 50, 200, 60}, late{kBeat + 70, 300, 62};
  Write({early, late});
  Click(At(kStep, 60));
  ASSERT_EQ(roll.chosen(), (Roll::Notes{early}));
  roll.Quantize();
  EXPECT_EQ(Written(), (std::vector<Note>{{kStep, 200, 60}, late}));
  EXPECT_EQ(roll.chosen(), (Roll::Notes{{kStep, 200, 60}}));
  EXPECT_EQ(session.undoes(), "Quantize Notes");
  roll.Delete();
  roll.Quantize();
  EXPECT_EQ(Written(), (std::vector<Note>{{kBeat, 300, 62}}));
  EXPECT_TRUE(roll.chosen().empty());
}

TEST_F(RollTest, QuantizesToTheGridThatIsChosen) {
  Choose("1/8T");
  EXPECT_EQ(roll.grid(), kBeat / 3);
  Write({{kBeat / 2 + 10, 100, 60}});
  roll.Quantize();
  EXPECT_EQ(Written()[0].start, 2 * kBeat / 3);
  Draw(At(2 * kBeat, 60));
  EXPECT_EQ(Written().back().length, kBeat / 3);
  Choose("1/4");
  roll.ChooseAll();
  roll.Quantize();
  EXPECT_EQ(Written()[0].start, kBeat);
}

// As it may have been played just before the clip came round again.
TEST_F(RollTest, ANoteNearestToTheEndGoesRoundOrStays) {
  const Note last{kBar - 20, 20, 60};
  Write({last});
  roll.Quantize();
  EXPECT_EQ(Written()[0], last);
  session.Edit("Turn On Loop", [](auto& song) { song.loop = engine::Loop{kBar, 2 * kBar}; });
  roll.Quantize();
  EXPECT_EQ(Written()[0].start, 0);
  Write({last});
  session.Edit("looping elsewhere", [](auto& song) { song.loop = engine::Loop{0, 2 * kBar}; });
  roll.Quantize();
  EXPECT_EQ(Written()[0], last);
  session.Edit("repeating", [](auto& song) { song.tracks[0].places[0].length = 2 * kBar; });
  roll.Quantize();
  EXPECT_EQ(Written()[0].start, 0);
}

TEST_F(RollTest, TwoThatLandInOnePlaceAreOne) {
  Write({{0, 100, 60}, {10, 100, 60}});
  roll.Quantize();
  EXPECT_EQ(Written(), (std::vector<Note>{{0, 100, 60}}));
}

TEST_F(RollTest, WhatChangesNothingIsNotAnEdit) {
  Write({{0, kBeat, 64}, {0, kBeat, 60}, {kBar - kBeat, 2 * kBeat, 70}});
  roll.Quantize();
  const auto end = At(kBar - 10, 70), to = end.translated(-60, 0);
  roll.mouseDown(Event(end, end));
  for (const auto at : {to, end}) roll.mouseDrag(Event(at, end));
  roll.mouseUp(Event(end, end));
  EXPECT_EQ(session.undoes(), "writing");
  EXPECT_EQ(Track().clips[0].length, kBar);
}

TEST_F(RollTest, TheGridIsTheSongs) {
  session.Edit("off the beat", [](auto& song) { song.tracks[0].places[0].start = kBar + 100; });
  Write({{kBeat, 100, 60}});
  roll.Quantize();
  EXPECT_EQ(Written()[0].start, kBeat - 100);
  Draw(At(10, 50));  // On a step that began before the clip did.
  EXPECT_EQ(Written()[0], (Note{0, kStep, 50}));
}

TEST_F(RollTest, WhatIsWrittenPastTheEndMakesTheClipLongerByBars) {
  Draw(At(kBar + kBeat, 60));
  EXPECT_EQ(Written().back(), (Note{kBar + kBeat, kStep, 60}));
  EXPECT_EQ(Track().clips[0].length, 2 * kBar);
  EXPECT_EQ(Track().places, (std::vector<Place>{{9, kBar, 2 * kBar}}));
  EXPECT_EQ(roll.spot()->place, Track().places[0]);
  session.Undo();
  EXPECT_EQ(Track().clips[0].length, kBar);
  EXPECT_TRUE(roll.isVisible());
  Drag(At(1.5 * kBeat, 64), At(kBar + 0.5 * kBeat, 64));  // A move, too.
  EXPECT_EQ(Track().clips[0].length, 2 * kBar);
}

TEST_F(RollTest, SoDoesTheEndOfANoteThatIsDrawnOrStretched) {
  Draw(At(3 * kBeat, 50), At(kBar + kBeat, 50));
  EXPECT_EQ(Track().clips[0].length, 2 * kBar);
  session.Undo();
  const auto end = At(2 * kBeat, 64).translated(-4, 0);
  Drag(end, end.translated(roll.XOf(3 * kBeat) - roll.XOf(0), 0));
  EXPECT_EQ(Written().back(), (Note{kBeat, 4 * kBeat, 64}));
  EXPECT_EQ(Track().clips[0].length, 2 * kBar);
}

TEST_F(RollTest, TheClipGrowsToTheEndOfABarOfTheSong) {
  session.Edit("off the bar", [](auto& song) { song.tracks[0].places[0].start = kBar + kBeat; });
  Draw(At(kBar - kBeat, 50), At(kBar + 3 * kBeat, 50));  // Which is where a bar ends.
  EXPECT_EQ(Written().back(), (Note{kBar - kBeat, kBar, 50}));
  EXPECT_EQ(Track().places, (std::vector<Place>{{9, kBar + kBeat, 2 * kBar - kBeat}}));
}

TEST_F(RollTest, ATailPastTheEndOfAMovedNoteDoesNot) {
  Drag(At(1.5 * kBeat, 64), At(3.5 * kBeat + 2 * kStep, 64));
  EXPECT_EQ(Written().back(), (Note{3 * kBeat + 2 * kStep, kBeat, 64}));
  EXPECT_EQ(Track().clips[0].length, kBar);
}

TEST_F(RollTest, ButNotWhereItIsRepeated) {
  session.Edit("repeating", [](auto& song) {
    song.tracks[0].places.push_back({.clip = 9, .start = 4 * kBar, .length = 2 * kBar});
  });
  Draw(At(kBar + kBeat, 60));
  EXPECT_EQ(Written().size(), 2u);
  Drag(At(1.5 * kBeat, 64), At(kBar + 3 * kBeat, 64));
  EXPECT_EQ(Written().back().start, kBar - kStep);
  roll.ChooseAll();  // They stay as far apart.
  Drag(At(kBeat / 2, 60), At(kBar + 3 * kBeat, 60));
  EXPECT_EQ(Written(), (std::vector<Note>{low, {kBar - kStep, kBeat, 64}}));
  const auto last = At(kBar - kStep + kBeat, 64).translated(-4, 0);
  Drag(last, last.translated(200, 0));
  EXPECT_EQ(Written().back(), (Note{kBar - kStep, kStep, 64}));
  Draw(At(2 * kBeat, 50), At(kBar + 3 * kBeat, 50));
  EXPECT_EQ(Written()[1], (Note{2 * kBeat, 2 * kBeat, 50}));
  EXPECT_EQ(Track().clips[0].length, kBar);
  // Nor does the pencil look as if it would draw there.
  roll.SetPencil(true);
  const auto pointer = [&](juce::Point<int> to) {
    roll.mouseMove(Event(to, to));
    return roll.getMouseCursor();
  };
  EXPECT_NE(pointer(At(3 * kBeat, 70)), juce::MouseCursor());
  EXPECT_EQ(pointer(At(kBar + kBeat, 70)), juce::MouseCursor());
}

TEST_F(RollTest, NorWhereOnlyAPartOfItPlays) {
  const auto draws = [&](const std::vector<Place>& places) {
    session.Edit("places", [&](auto& song) { song.tracks[0].places = places; });
    roll.Open({1, places[0]});
    const auto before = Written().size();
    Draw(At(kBar + kBeat, 60));
    return Written().size() > before;
  };
  EXPECT_FALSE(draws({{9, kBar, 2 * kBeat}}));
  EXPECT_FALSE(draws({{9, kBar, 2 * kBeat, kBeat}}));
  EXPECT_FALSE(draws({{9, kBar, kBar}, {9, 3 * kBar, kBar, kBeat}}));  // Which goes round.
  EXPECT_TRUE(draws({{9, kBar, kBar}, {9, 3 * kBar, 2 * kBeat, kBeat}}));
}

TEST_F(RollTest, NothingReachesPastAnEndThatIsOffTheGrid) {
  session.Edit("an odd end", [](auto& song) {
    song.tracks[0].clips[0].length = kBar - 100;
    song.tracks[0].places[0].length = 2 * kBar;
  });
  Draw(At(kBar - kStep + 10, 50));
  EXPECT_EQ(Written().back(), (Note{kBar - kStep, kStep - 100, 50}));
}

TEST_F(RollTest, LeavesNotesThatAreNeverHeard) {
  const Note hidden{kBar + kBeat, kBeat, 60};
  Write({low, hidden});
  Drag(At(2 * kBeat, 50), At(kBar + 1.5 * kBeat, 70), kShift);
  EXPECT_TRUE(roll.chosen().empty());
  roll.ChooseAll();
  EXPECT_EQ(roll.chosen(), (Roll::Notes{low}));
  Click(At(kBar + 1.1 * kBeat, 60), kShift);
  EXPECT_EQ(roll.chosen(), (Roll::Notes{low}));
  roll.Delete();
  EXPECT_TRUE(roll.empty());
}

TEST_F(RollTest, OfTwoPlacesThatBeginTogetherItStaysAtItsOwn) {
  session.Edit("two",
               [](auto& song) { song.tracks[0].places = {{9, kBar, kBeat}, {9, kBar, kBar}}; });
  EXPECT_EQ(roll.spot()->place.length, kBar);
}

TEST_F(RollTest, StaysWithItsClipWhereAnotherBegins) {
  session.Edit("another", [](auto& song) {
    song.tracks[0].clips.push_back({.id = 10, .name = "", .length = kBar});
    song.tracks[0].places = {{10, 0, kBar}, {9, kBar, kBar}, {9, 3 * kBar, kBar}};
  });
  session.Edit("moving", [](auto& song) { song.tracks[0].places[1].start = 0; });
  EXPECT_EQ(roll.spot()->place, (Place{9, 0, kBar}));
  session.Undo();
  EXPECT_EQ(roll.spot()->place, (Place{9, kBar, kBar}));
  session.Edit("clearing",
               [](auto& song) { song.tracks[0].places.erase(song.tracks[0].places.begin() + 1); });
  EXPECT_FALSE(roll.isVisible());  // Not at its other place.
}

TEST_F(RollTest, NothingElseHappensInADrag) {
  Click(At(1.5 * kBeat, 64));
  roll.Copy();
  const auto from = At(kBeat / 2, 60), to = At(kBeat / 2, 126);
  roll.mouseDown(Event(from, from));
  roll.mouseDrag(Event(to, from));
  roll.ChooseAll();
  roll.Quantize();
  roll.Delete();
  roll.ChooseNone();
  roll.Cut();
  roll.Duplicate();
  roll.Nudge(1, 0);
  roll.Copy();
  roll.Paste();
  EXPECT_EQ(roll.chosen(), (Roll::Notes{low}));
  EXPECT_EQ(session.undoes(), "a riff");
  roll.mouseUp(Event(to, from));
  EXPECT_EQ(Written()[0].key, 126);
  roll.Paste();
  EXPECT_EQ(roll.chosen(), (Roll::Notes{{0, kBeat, 64}}));  // Not what was chosen in the drag.
}

TEST_F(RollTest, WhatIsBeforeTheSongKeepsToTheGrid) {
  session.Edit("cut", [](auto& song) {
    song.tracks[0].places = {{.clip = 9, .start = 0, .length = kBeat, .offset = 2 * kBeat}};
  });
  Write({{10, 100, 60}, {kBeat - 10, 100, 60}, {kBeat + 10, 100, 60}});
  roll.Quantize();
  EXPECT_EQ(Written(), (std::vector<Note>{{0, 100, 60}, {kBeat, 100, 60}}));
  Draw(At(kBeat / 2 + 10, 50));
  EXPECT_EQ(roll.chosen(), (Roll::Notes{{kBeat / 2, kStep, 50}}));
}

TEST_F(RollTest, AnotherSongClosesIt) {
  const auto file = juce::File(::testing::TempDir()).getChildFile("Same.mqstudio");
  ASSERT_TRUE(project::Save(session.song(), file));
  ASSERT_TRUE(session.Open(file));
  EXPECT_FALSE(roll.isVisible());
  file.deleteRecursively();
}

TEST_F(RollTest, ClosingItEndsADrag) {
  const auto at = At(2 * kBeat, 50);
  Click(at);
  const auto before = Shot();
  roll.mouseDown(Event(at, at, 0, 2));
  ASSERT_FALSE(Changed(before, Shot()).isEmpty());  // It is being drawn.
  roll.Close();
  roll.mouseUp(Event(at, at, 0, 2));
  EXPECT_EQ(session.undoes(), "a riff");
  EXPECT_TRUE(roll.chosen().empty());
}

TEST_F(RollTest, TheLastLineOfABarCanBeNearerThanAStep) {
  session.Edit("7/8", [](auto& song) {
    song.meters = {{0, 7, 8}};
    song.tracks[0].places[0] = {9, 0, 2 * kBar};
    song.tracks[0].clips[0].length = 2 * kBar;
  });
  Choose("1/4");
  // From the last beat of each bar to the next bar is half a beat.
  constexpr engine::Tick kLine = 3 * kBeat, kNext = 7 * kBeat / 2, kMiddle = (kLine + kNext) / 2;
  for (const engine::Tick bar : {engine::Tick{0}, kNext}) {
    Write({{bar + kMiddle - 1, 100, 60}, {bar + kMiddle, 100, 62}, {bar + kNext - 60, 100, 64}});
    roll.Quantize();
    EXPECT_EQ(Written(),
              (std::vector<Note>{
                  {bar + kLine, 100, 60}, {bar + kNext, 100, 62}, {bar + kNext, 100, 64}}));
  }
}

TEST_F(RollTest, AltDrawsFromWhereTheMouseIs) {
  const auto at = At(2 * kBeat + kStep / 2, 50);
  const auto start = std::llround(roll.TickAt(at.x));
  ASSERT_NE(start % kStep, 0);
  Draw(at, at, kAlt);
  EXPECT_EQ(roll.chosen(), (Roll::Notes{{start, kStep, 50}}));
  session.Undo();
  const auto to = at.translated(50, 0);
  Draw(at, to, kAlt);
  EXPECT_EQ(roll.chosen(), (Roll::Notes{{start, std::llround(roll.TickAt(to.x)) - start, 50}}));
}

TEST_F(RollTest, TheGridBeginsAtEachBar) {
  session.Edit("7/8", [](auto& song) { song.meters = {{0, 7, 8}}; });
  Choose("1/4");
  Draw(At(1.1 * kBeat, 50));  // The clip begins half a beat into the second bar.
  EXPECT_EQ(roll.chosen(), (Roll::Notes{{kBeat / 2, kBeat, 50}}));
}

// The take is a clip of its own, which only the song shows.
TEST_F(RollTest, ClosesToRecord) {
  transport.on_change = [this] { roll.Refresh(); };
  transport.Record();
  EXPECT_FALSE(roll.isVisible());
  roll.Open({1, {9, kBar, kBar}});
  EXPECT_FALSE(roll.isVisible());
  transport.on_change = [] {};
}

TEST_F(RollTest, TheClickThatClosesAMenuDrawsNothing) {
  Click(At(2 * kBeat, 50));
  juce::Component menu;
  menu.enterModalState(false);
  roll.Tick();
  menu.exitModalState(0);
  Click(At(2 * kBeat, 50), 0, 2);
  EXPECT_EQ(Written().size(), 2u);
  roll.Tick();
  Click(At(2 * kBeat, 50), 0, 2);
  EXPECT_EQ(Written().size(), 3u);
}

TEST_F(RollTest, NorDoTheNextOfAFastQuadrupleThatOpenedIt) {
  roll.Open({1, {9, kBar, kBar}});
  Click(At(2 * kBeat, 50), 0, 3);
  Click(At(2 * kBeat, 50), 0, 4);
  EXPECT_EQ(Written().size(), 2u);
  Draw(At(2 * kBeat, 50));
  Click(At(3 * kBeat, 50), 0, 3);  // Two more, faster than they can be told apart.
  Click(At(3 * kBeat, 50), 0, 4);
  EXPECT_EQ(Written().size(), 4u);
}

TEST_F(RollTest, ShadesWhatItsPlaceNeverPlays) {
  Write({});
  const auto shades = [&](const Place& place) {
    session.Edit("a place", [&](auto& song) { song.tracks[0].places[0] = place; });
    roll.Open({1, place});
    const auto shot = Shot();
    const auto colour = [&](engine::Tick tick) {
      return shot.getPixelAt(roll.XOf(tick) + 3, roll.YOf(55) + 4);
    };
    std::string beats;
    for (int beat = 0; beat < 4; ++beat)
      beats += colour(beat * kBeat) == audio::look::kSlate.well ? '-' : 'x';
    return beats;
  };
  EXPECT_EQ(shades({9, kBar, kBar}), "----");
  EXPECT_EQ(shades({9, kBar, 3 * kBar}), "----");
  EXPECT_EQ(shades({9, kBar, 2 * kBeat, kBeat}), "x--x");
  EXPECT_EQ(shades({9, kBar, 2 * kBeat, 3 * kBeat}), "-xx-");  // Which goes round.
}

TEST_F(RollTest, SaysWhatElseItChanges) {
  EXPECT_EQ(roll.words(), "Track 1");
  const auto more = [&](engine::Tick start) {
    session.Edit("one more", [=](auto& song) {
      song.tracks[0].places.push_back({.clip = 9, .start = start, .length = kBar});
    });
  };
  more(4 * kBar);
  EXPECT_EQ(roll.words(), "Track 1. Linked to 1 other clip");
  more(6 * kBar);
  EXPECT_EQ(roll.words(), "Track 1. Linked to 2 other clips");
}

TEST_F(RollTest, FollowsAClipThatMovesAndClosesOnceItHasGone) {
  session.Edit("moving", [](auto& song) { song.tracks[0].places[0].start = 5 * kBar; });
  EXPECT_EQ(roll.spot()->place.start, 5 * kBar);
  EXPECT_EQ(roll.XOf(0), Roll::kPiano);
  session.Edit("clearing", [](auto& song) {
    song.tracks[0].places.clear();
    song.tracks[0].clips.clear();
  });
  EXPECT_FALSE(roll.isVisible());
  EXPECT_FALSE(roll.spot());
}

TEST_F(RollTest, ClosesWithItsKeyOrForAnotherTrack) {
  KeyOf("back").onClick();
  EXPECT_FALSE(roll.isVisible());
  roll.Open({1, {9, kBar, kBar}});
  EXPECT_TRUE(roll.isVisible());
  session.Select(2);
  EXPECT_FALSE(roll.isVisible());
  roll.Open({1, {9, kBar, kBar}});  // Which chooses its track.
  EXPECT_TRUE(roll.isVisible());
  EXPECT_EQ(session.track(), 1);
  roll.Open({1, {7, 0, kBar}});  // There is no such clip.
  EXPECT_FALSE(roll.isVisible());
}

TEST_F(RollTest, ANoteThatGoesAsItIsDraggedStaysGone) {
  const auto from = At(10, 60), to = At(2 * kBeat, 62);
  roll.mouseDown(Event(from, from));
  roll.mouseDrag(Event(to, from));
  Write({high});
  roll.mouseDrag(Event(to, from));
  roll.mouseUp(Event(to, from));
  EXPECT_EQ(Written(), (std::vector<Note>{high}));
  Write({low, high});
  roll.ChooseAll();
  roll.mouseDown(Event(from, from));
  Write({high});
  roll.mouseDrag(Event(to, from));
  roll.mouseUp(Event(to, from));
  EXPECT_EQ(Written(), (std::vector<Note>{high}));  // Nor does another move instead.
}

TEST_F(RollTest, AClickOnTheRulerGoesThere) {
  Click({roll.XOf(2 * kBeat) + 2, Roll::kHeader + 5});
  EXPECT_EQ(transport.position(), kBar + 2 * kBeat);
  EXPECT_EQ(Written().size(), 2u);
}

TEST_F(RollTest, TheLineGoesRoundWithEachRepeat) {
  session.Edit("repeating", [](auto& song) { song.tracks[0].places[0].length = 3 * kBar; });
  auto& line = *roll.findChildWithID("line");
  const auto shows = [&](engine::Tick at) {
    transport.GoTo(at);
    roll.Tick();
    return line.isVisible();
  };
  EXPECT_FALSE(shows(kBar - 1));
  EXPECT_TRUE(shows(kBar + kBeat));
  EXPECT_EQ(line.getX(), roll.XOf(kBeat));
  EXPECT_TRUE(shows(3 * kBar + kBeat));
  EXPECT_EQ(line.getX(), roll.XOf(kBeat));
  EXPECT_FALSE(shows(4 * kBar));
}

TEST_F(RollTest, ShowsOnlyThePartOfAPlaceThatPlays) {
  session.Edit("a part", [](auto& song) { song.tracks[0].places[0].offset = kBeat; });
  EXPECT_EQ(roll.XOf(0), Roll::kPiano);  // All of the clip, all the same.
  transport.GoTo(kBar);
  roll.Tick();
  EXPECT_EQ(roll.findChildWithID("line")->getX(), roll.XOf(kBeat));
}

TEST_F(RollTest, TheWheelScrollsAndZooms) {
  const juce::MouseWheelDetails up{0.0f, 0.25f, false, true, false};
  const int before = roll.YOf(60);
  roll.mouseWheelMove(Event({}, {}), up);
  EXPECT_EQ(roll.YOf(60), before + 64);
  for (int i = 0; i < 40; ++i) roll.mouseWheelMove(Event({}, {}), up);
  EXPECT_EQ(roll.YOf(127), Roll::kTop);
  for (int i = 0; i < 80; ++i) roll.mouseWheelMove(Event({}, {}), {0, -0.25f, false, true, false});
  EXPECT_EQ(roll.YOf(0) + Roll::kKey, roll.getHeight());
  const auto at = At(2 * kBeat, 60);
  const int beat = roll.XOf(kBeat) - roll.XOf(0);
  roll.mouseWheelMove(Event(at, at, juce::ModifierKeys::commandModifier),
                      {0.0f, 1.0f, false, true, false});
  EXPECT_NEAR(roll.XOf(kBeat) - roll.XOf(0), 2 * beat, 1);
  EXPECT_NEAR(roll.XOf(2 * kBeat), at.x, 2);
  roll.mouseWheelMove(Event({}, {}), {9.0f, 0.0f, false, true, false});
  EXPECT_EQ(roll.XOf(0), Roll::kPiano);  // Nothing is before the start.
  roll.Zoom(0.5);
  EXPECT_NEAR(roll.XOf(kBeat) - roll.XOf(0), beat, 1);
}

TEST_F(RollTest, MagnifiesAroundThePointer) {
  const auto at = At(2 * kBeat, 60);
  const int beat = roll.XOf(kBeat) - roll.XOf(0);
  roll.mouseMagnify(Event(at, at), 2);
  EXPECT_NEAR(roll.XOf(kBeat) - roll.XOf(0), 2 * beat, 1);
  EXPECT_NEAR(roll.XOf(2 * kBeat), at.x, 2);
}

TEST_F(RollTest, TheLineIsNeverOverThePiano) {
  roll.Zoom(2);
  for (int i = 0; i < 9; ++i) roll.mouseWheelMove(Event({}, {}), {-9.0f, 0, false, true, false});
  EXPECT_EQ(roll.XOf(kBar), Roll::kPiano);  // No further than the end.
  transport.GoTo(kBar + 3.9 * kBeat);
  roll.Tick();
  EXPECT_FALSE(roll.findChildWithID("line")->isVisible());
}

TEST_F(RollTest, ShowsWhatADragWouldChooseAndItsBox) {
  const auto from = At(1.5 * kBeat, 66), to = At(3 * kBeat, 63);
  roll.mouseDown(Event(from, from, kShift));
  const auto before = Shot();
  roll.mouseDrag(Event(to, from, kShift));
  const auto during = Shot();
  const auto differs = [&](juce::Point<int> at) {
    return before.getPixelAt(at.x, at.y) != during.getPixelAt(at.x, at.y);
  };
  EXPECT_TRUE(differs({roll.XOf(kBeat) + 3, roll.YOf(64) + 5}));       // The note.
  EXPECT_TRUE(differs({to.x, roll.YOf(65) + 5}));                      // The box.
  EXPECT_FALSE(differs({(from.x + to.x) / 2 + 3, roll.YOf(65) + 5}));  // Not in it.
  roll.mouseUp(Event(to, from, kShift));
}

TEST_F(RollTest, ShowsNotesWhereTheyAreAndAsTheyAreDragged) {
  const auto before = Shot();
  Write({low, high, {2 * kBeat, kBeat, 65}});
  const auto drawn = Changed(before, Shot());
  EXPECT_NEAR(drawn.getX(), roll.XOf(2 * kBeat), 1);
  EXPECT_NEAR(drawn.getRight(), roll.XOf(3 * kBeat), 1);
  EXPECT_NEAR(drawn.getY(), roll.YOf(65), 1);
  EXPECT_NEAR(drawn.getBottom(), roll.YOf(64), 1);
  const auto cell = roll.getLocalBounds().withTop(Roll::kTop);
  const std::vector<std::pair<juce::Point<int>, juce::Point<int>>> drags{
      {At(2.5 * kBeat, 65), At(3.5 * kBeat, 67)},                  // Moves.
      {At(4 * kBeat, 67).translated(-4, 0), At(3.5 * kBeat, 67)},  // Stretches.
      {At(2 * kBeat, 55), At(3 * kBeat, 55)}};                     // Draws.
  for (const auto& [from, to] : drags) {
    const int clicks = from.y == At(0, 55).y ? 2 : 1;
    roll.mouseDown(Event(from, from, 0, clicks));
    const auto pressed = Shot();
    roll.mouseDrag(Event(to, from));
    const auto during = Shot();
    roll.mouseUp(Event(to, from));
    EXPECT_FALSE(Changed(pressed, during).isEmpty());
    EXPECT_TRUE(Changed(during, Shot()).getIntersection(cell).isEmpty());
  }
}

TEST_F(RollTest, ShowsWhatIsChosenAndTheGrid) {
  const auto before = Shot();
  roll.ChooseAll();
  EXPECT_FALSE(Changed(before, Shot()).isEmpty());
  Choose("1/32");
  const auto fine = Shot();
  Choose("1/4");
  const auto body = roll.getLocalBounds().withTop(Roll::kTop).withLeft(Roll::kPiano);
  EXPECT_FALSE(Changed(fine, Shot()).getIntersection(body).isEmpty());
}

TEST_F(RollTest, ThePointerSaysWhereANoteStretches) {
  const auto cursor = [&](juce::Point<int> at) {
    roll.mouseMove(Event(at, at));
    return roll.getMouseCursor();
  };
  EXPECT_TRUE(cursor(At(kBeat, 60).translated(-4, 0)) == juce::MouseCursor::LeftRightResizeCursor);
  EXPECT_TRUE(cursor(At(kBeat / 2, 60)) == juce::MouseCursor::NormalCursor);
  EXPECT_TRUE(cursor(At(kBeat / 2, 61)) == juce::MouseCursor::NormalCursor);
}

// As it is over where they are on the track.
TEST_F(RollTest, TheTracksPluginsAreInReach) {
  const juce::Component* beside = nullptr;
  roll.show = [&](const juce::PopupMenu&, juce::Component* from) { beside = from; };
  session.Edit("a name", [](auto& song) { song.tracks[0].name = "A track with a long name"; });
  for (const auto& [id, title] : {std::pair("instrument", "+ Instrument"), {"effects", "+ FX"}}) {
    auto& slot = dynamic_cast<Device&>(*roll.findChildWithID(id));
    EXPECT_TRUE(slot.isVisible());
    EXPECT_EQ(slot.getTitle(), title);
    slot.clicked(juce::ModifierKeys::leftButtonModifier);
    EXPECT_EQ(beside, &slot);
    for (const auto* const key : {"back", "grid", "quantize"})
      EXPECT_FALSE(roll.findChildWithID(key)->getBounds().intersects(slot.getBounds())) << key;
  }
}

}  // namespace
}  // namespace studio
