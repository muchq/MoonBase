#include "domains/media/apps/studio/commands.h"

#include <gtest/gtest.h>

#include "domains/media/apps/studio/answers.h"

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

  const juce::ScopedJuceInitialiser_GUI juce_;
  const juce::File home = juce::File(::testing::TempDir()).getChildFile("home");
  const juce::File song = home.getChildFile("Song.mqstudio");
  const juce::File other = home.getChildFile("Other.mqstudio");
  Session session{juce::File("/nonexistent/engine"), home.getChildFile("Untitled.mqstudio")};
  Answers dialogs;
  Files files{session, dialogs};
  Commands commands{session, files};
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
  juce::StringArray items;
  const auto menu = commands.getMenuForIndex(0, "File");
  for (juce::PopupMenu::MenuItemIterator each(menu); each.next();)
    if (!each.getItem().isSeparator) items.add(each.getItem().text);
  EXPECT_EQ(items.joinIntoString(", "), "New, Open..., Save, Save as..., Quit");
}

TEST_F(CommandsTest, UndoSaysWhatItTakesBack) {
  const auto items = [&] {
    juce::StringArray texts;
    const auto menu = commands.getMenuForIndex(1, "Edit");
    for (juce::PopupMenu::MenuItemIterator each(menu); each.next();)
      texts.add(each.getItem().text + (each.getItem().isEnabled ? "" : " (off)"));
    return texts.joinIntoString(", ");
  };
  const auto name = [&] { return session.song().tracks[0].name; };
  EXPECT_EQ(items(), "Undo (off), Redo (off)");
  session.Edit("renaming", [](auto& song) { song.tracks[0].name = "Lead"; });
  EXPECT_EQ(items(), "Undo renaming, Redo (off)");
  Press('z');
  EXPECT_EQ(name(), "Track 1");
  EXPECT_EQ(items(), "Undo (off), Redo renaming");
  Press('z', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier);
  EXPECT_EQ(name(), "Lead");
}

}  // namespace
}  // namespace studio
