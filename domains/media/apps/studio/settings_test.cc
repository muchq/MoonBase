#include "domains/media/apps/studio/settings.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdlib>
#include <functional>
#include <thread>

#include "domains/media/apps/studio/answers.h"

namespace studio {
namespace {

juce::File Runfile(const char* variable) {
  return juce::File::getCurrentWorkingDirectory().getChildFile(std::getenv(variable));
}

// Of a player with one plug-in in the system's folder and another somewhere else.
class SettingsTest : public ::testing::Test {
 protected:
  SettingsTest() {
    home.deleteRecursively();
    setenv("HOME", home.getFullPathName().toRawUTF8(), 1);
    setenv("KEYBOARD", "/dev/null", 1);
    EXPECT_TRUE(Runfile("EXAMPLE").copyDirectoryTo(home.getChildFile(".vst3/Example.vst3")));
    EXPECT_TRUE(Runfile("FAULTY").copyDirectoryTo(disk.getChildFile("Faulty.vst3")));
    library.on_change = [this] {
      if (!library.looking()) session.SetInstalled(library.finds().plugins);
    };
  }
  ~SettingsTest() override { home.deleteRecursively(); }

  [[nodiscard]] bool Until(const std::function<bool()>& so) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (!so() && std::chrono::steady_clock::now() < end) {
      session.engine().Tick();
      library.Tick();
      settings.Refresh();
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return so();
  }
  void Look() {
    library.Look();
    Looked();
  }
  void Looked() {
    ASSERT_TRUE(Until([&] { return !library.looking(); }));
    settings.Refresh();
  }

  struct Item {
    juce::String text;
    bool ticked;
    std::function<void()> action;
  };
  static std::vector<Item> Items(const juce::PopupMenu& menu) {
    std::vector<Item> items;
    for (juce::PopupMenu::MenuItemIterator each(menu); each.next();)
      if (const auto& item = each.getItem(); !item.isSeparator)
        items.push_back({item.text, item.isTicked, item.action});
    return items;
  }
  static void Choose(const juce::PopupMenu& menu, const juce::String& text) {
    for (const auto& item : Items(menu))
      if (item.text == text) return item.action();
    ADD_FAILURE() << "no " << text;
  }
  // The row that starts with this.
  const Settings::Row& RowOf(const juce::String& text) {
    for (const auto& row : settings.rows())
      if (row.text == text) return row;
    static const Settings::Row kNone;
    ADD_FAILURE() << "no " << text;
    return kNone;
  }
  // Presses what it has at its end.
  void Act(const juce::String& text) {
    const auto act = RowOf(text).act;
    ASSERT_TRUE(act) << text;
    act();
    settings.Refresh();
  }
  // What is under this heading.
  juce::StringArray Under(const juce::String& heading) {
    juce::StringArray texts;
    bool in = false;
    for (const auto& row : settings.rows()) {
      if (row.heading) in = row.text == heading;
      if (in && !row.heading) texts.add(row.text);
    }
    return texts;
  }
  juce::String Shows(const char* id) {
    return dynamic_cast<audio::Key&>(*settings.findChildWithID(id)).getTitle();
  }

  const juce::ScopedJuceInitialiser_GUI juce_;
  const juce::File home = juce::File(::testing::TempDir()).getChildFile("home");
  const juce::File disk = home.getChildFile("disk");
  Session session{Runfile("SILENT_ENGINE"), home.getChildFile("Untitled.mqstudio")};
  Library library{Runfile("HELPER"), home.getChildFile("list.xml")};
  Answers dialogs;
  Settings settings{session, library, dialogs};
};

TEST_F(SettingsTest, ChoosesWhereItPlaysAndHowQuickly) {
  EXPECT_FALSE(Items(settings.Buffers()).empty());
  ASSERT_TRUE(Until([&] { return session.engine().devices().playing.isNotEmpty(); }));
  const auto outputs = Items(settings.Outputs());
  EXPECT_EQ(outputs.at(0).text, "System output");
  EXPECT_TRUE(outputs.at(0).ticked);
  EXPECT_EQ(Shows("output"), "Output: System output (Speakers)");
  EXPECT_EQ(Shows("buffer"), "Buffer: 480 samples (10.0 ms) at 48 kHz");
  Choose(settings.Outputs(), "Headphones");
  EXPECT_TRUE(Until([&] { return session.engine().devices().playing == "Headphones"; }));
  Choose(settings.Buffers(), "256 samples (5.3 ms)");
  EXPECT_TRUE(Until([&] { return session.engine().devices().buffer == 256; }));
  EXPECT_EQ(session.engine().choice().output, "Headphones");
  EXPECT_EQ(Shows("output"), "Output: Headphones");
}

TEST_F(SettingsTest, TurnsKeyboardsOffAndOn) {
  ASSERT_TRUE(Until([&] { return !session.engine().devices().inputs.empty(); }));
  EXPECT_EQ(Shows("keyboards"), "Keyboards: Keyboard");
  Choose(settings.Keyboards(), "Keyboard");
  EXPECT_EQ(session.engine().choice().off, juce::StringArray("Keyboard"));
  ASSERT_TRUE(Until([&] { return !session.engine().devices().inputs[0].on; }));
  EXPECT_EQ(Shows("keyboards"), "Keyboards: All off");
  Choose(settings.Keyboards(), "Keyboard");
  EXPECT_TRUE(session.engine().choice().off.isEmpty());
}

TEST_F(SettingsTest, AnOutputThatHasGoneStaysChosen) {
  ASSERT_TRUE(Until([&] { return session.engine().devices().playing.isNotEmpty(); }));
  session.engine().Choose({"Old headphones", 0, {}});
  const auto last = Items(settings.Outputs()).back();
  EXPECT_EQ(last.text, "Old headphones (not connected)");
  EXPECT_TRUE(last.ticked);
}

TEST_F(SettingsTest, NewTracksHaveWhatThePlayerChooses) {
  Look();
  EXPECT_EQ(Shows("new tracks"), "Instrument on new tracks: None");
  Choose(settings.Instruments(), "Example");
  settings.Refresh();
  EXPECT_EQ(Shows("new tracks"), "Instrument on new tracks: Example");
  EXPECT_TRUE(Items(settings.Instruments()).at(1).ticked);
  session.AddTrack();
  ASSERT_NE(session.instrument(), nullptr);
  EXPECT_EQ(session.instrument()->name, "Example");
  Choose(settings.Instruments(), "None");
  session.AddTrack();
  EXPECT_EQ(session.instrument(), nullptr);
}

TEST_F(SettingsTest, AddsAFolderAndRemovesIt) {
  Look();
  EXPECT_EQ(Under("Plug-ins").joinIntoString(", "), "Example");
  EXPECT_TRUE(Under("Folders").contains("~/.vst3"));
  EXPECT_TRUE(RowOf("~/.vst3").key.isEmpty());
  dialogs.folder = disk;
  Act("Folders");
  Looked();
  EXPECT_EQ(dialogs.title, "Add a folder of plug-ins");
  EXPECT_EQ(Under("Plug-ins").joinIntoString(", "), "Example, Faulty");
  EXPECT_EQ(RowOf("~/disk").key, "Remove");
  Act("~/disk");
  Looked();
  EXPECT_EQ(Under("Plug-ins").joinIntoString(", "), "Example");
  dialogs.folder = juce::File();  // As when it is cancelled.
  Act("Folders");
  EXPECT_TRUE(library.folders().isEmpty());
}

TEST_F(SettingsTest, SaysWhatIsLeftOutAndTriesItAgain) {
  const auto empty = home.getChildFile(".vst3/Faulty.vst3");
  ASSERT_TRUE(empty.replaceWithText("nothing"));
  Look();
  EXPECT_EQ(Under("Left out").joinIntoString(", "), "Faulty.vst3");
  EXPECT_EQ(RowOf("Faulty.vst3").detail, "Nothing in it");
  empty.deleteFile();
  ASSERT_TRUE(Runfile("FAULTY").copyDirectoryTo(empty));
  Act("Faulty.vst3");
  Looked();
  EXPECT_TRUE(Under("Left out").isEmpty());
  EXPECT_EQ(Under("Plug-ins").joinIntoString(", "), "Example, Faulty");
}

TEST_F(SettingsTest, HidesAPluginAndShowsItAgain) {
  Look();
  EXPECT_EQ(RowOf("Example").detail, "MuchQ, VST3");
  Act("Example");
  EXPECT_TRUE(session.Instruments().isEmpty());
  EXPECT_EQ(RowOf("Example").key, "Show");
  Act("Example");
  EXPECT_EQ(session.Instruments().size(), 1);
  EXPECT_EQ(RowOf("Example").key, "Hide");
}

TEST_F(SettingsTest, EveryRowInViewHasItsKey) {
  dialogs.folder = disk;
  library.SetFolders({disk.getFullPathName()});
  Looked();
  auto& list = dynamic_cast<juce::ListBox&>(*settings.findChildWithID("plug-ins"));
  for (int i = 0; i < static_cast<int>(settings.rows().size()); ++i) {
    auto* const line = list.getComponentForRowNumber(i);
    ASSERT_NE(line, nullptr) << i;
    const auto& row = settings.rows()[static_cast<size_t>(i)];
    auto& key = *line->findChildWithID("act");
    EXPECT_EQ(key.isVisible(), row.key.isNotEmpty()) << row.text;
    if (row.key.isNotEmpty()) {
      EXPECT_EQ(key.getTitle(), row.key + " " + row.text);
    }
  }
}

}  // namespace
}  // namespace studio
