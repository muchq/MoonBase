#include "domains/media/apps/studio/devices.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <utility>
#include <vector>

#include "domains/media/libs/audio/testing/repaints.h"

namespace studio {
namespace {

using audio::look::kGrid;

class DevicesTest : public ::testing::Test {
 protected:
  DevicesTest() {
    session.on_change = [this] { devices.Refresh(); };
    devices.show = [this](juce::PopupMenu menu, juce::Component&) { shown = std::move(menu); };
    devices.setLookAndFeel(&look);
    devices.setSize(112 * kGrid, Devices::kHeight);
    devices.Refresh();
  }
  ~DevicesTest() override {
    session.on_change = [] {};
    devices.setLookAndFeel(nullptr);
  }

  static juce::PluginDescription Plugin(const char* name, bool instrument = false) {
    juce::PluginDescription plugin;
    plugin.pluginFormatName = "VST3";
    plugin.name = name;
    plugin.manufacturerName = "MuchQ";
    plugin.fileOrIdentifier = juce::String("/") + name;
    plugin.uniqueId = plugin.name.hashCode();
    plugin.isInstrument = instrument;
    plugin.numInputChannels = plugin.numOutputChannels = 2;
    return plugin;
  }
  using Items = std::vector<std::pair<juce::String, bool>>;
  static Items ItemsOf(const juce::PopupMenu& menu) {
    Items items;
    for (juce::PopupMenu::MenuItemIterator each(menu); each.next();)
      if (const auto& item = each.getItem(); !item.isSeparator && !item.isSectionHeader)
        items.emplace_back(item.text + (item.isTicked ? " (ticked)" : ""), item.isEnabled);
    return items;
  }
  static void Choose(const juce::PopupMenu& menu, const juce::String& text) {
    for (juce::PopupMenu::MenuItemIterator each(menu); each.next();)
      if (each.getItem().text == text) return each.getItem().action();
    ADD_FAILURE() << "no " << text;
  }
  // From the left.
  std::vector<juce::String> Titles() const {
    std::vector<const juce::Component*> keys;
    for (const auto* const each : devices.getChildren())
      if (each->getComponentID().startsWith("effect ")) keys.push_back(each);
    std::ranges::sort(keys, {}, [](const auto* key) { return key->getX(); });
    std::vector<juce::String> titles;
    for (const auto* const key : keys) titles.push_back(key->getTitle());
    return titles;
  }
  juce::Button& KeyOf(const juce::String& id) {
    auto* const key = dynamic_cast<juce::Button*>(devices.findChildWithID(id));
    EXPECT_NE(key, nullptr) << id;
    return *key;
  }
  juce::Button& KeyOf(int effect) { return KeyOf("effect " + juce::String(effect)); }
  bool Shows(const char* id) {
    const auto* const there = devices.findChildWithID(id);
    return there != nullptr && there->isVisible();
  }

  const juce::ScopedJuceInitialiser_GUI juce_;
  audio::look::LookAndFeel look{audio::look::kRust};
  Session session{juce::File("/nonexistent"),
                  juce::File(::testing::TempDir()).getChildFile("Untitled.mqstudio")};
  juce::PopupMenu shown;  // The last one.
  Devices devices{session};
};

TEST_F(DevicesTest, OffersWhatIsInstalled) {
  EXPECT_EQ(ItemsOf(devices.Adds()), (Items{{"No effects found", false}}));
  session.SetInstalled({Plugin("Toasty"), Plugin("Moono", true), Plugin("Belfry")});
  EXPECT_EQ(ItemsOf(devices.Adds()), (Items{{"Belfry", true}, {"Toasty", true}}));
}

// What it moves would be the same.
TEST_F(DevicesTest, AddsNoneToWhatMovesOthers) {
  session.SetInstalled({Plugin("Toasty")});
  session.SetMover(true);
  EXPECT_EQ(ItemsOf(devices.Adds()), (Items{{"Not available on modulator tracks", false}}));
  session.Select(engine::kMix);
  EXPECT_EQ(ItemsOf(devices.Adds()), (Items{{"Toasty", true}}));
}

TEST_F(DevicesTest, ShowsThoseOfTheChosenTrackOrTheMainOne) {
  session.SetInstalled({Plugin("Toasty"), Plugin("Belfry"), Plugin("Quokka")});
  Choose(devices.Adds(), "Toasty");
  Choose(devices.Adds(), "Belfry");
  session.Select(engine::kMix);
  Choose(devices.Adds(), "Quokka");
  EXPECT_EQ(Titles(), std::vector<juce::String>{"Quokka"});
  EXPECT_FALSE(Shows("instrument"));
  session.Select(1);
  EXPECT_EQ(Titles(), (std::vector<juce::String>{"Toasty", "Belfry"}));
  EXPECT_TRUE(Shows("instrument"));
  EXPECT_FALSE(Shows("targets"));
  session.AddTrack();
  EXPECT_TRUE(Titles().empty());
  session.AddBus();
  EXPECT_FALSE(Shows("instrument"));
  session.New();
  EXPECT_TRUE(Titles().empty());
}

// But while the main one is, it is that one's.
TEST_F(DevicesTest, OneThatMovesOthersSaysHowMany) {
  session.SetMover(true);
  EXPECT_TRUE(Shows("targets"));
  EXPECT_EQ(devices.findChildWithID("targets")->getTitle(), "No targets");
  session.Select(engine::kMix);
  EXPECT_FALSE(Shows("targets"));
}

TEST_F(DevicesTest, EachCanBeBypassedMovedAndRemoved) {
  session.SetInstalled({Plugin("Toasty"), Plugin("Belfry")});
  Choose(devices.Adds(), "Toasty");
  Choose(devices.Adds(), "Belfry");
  const int toasty = session.song().tracks[0].effects[0].id;
  EXPECT_TRUE(KeyOf(toasty).getToggleState());
  // Its editor opens once it plays, which it can't here.
  EXPECT_EQ(ItemsOf(devices.MenuOf(toasty)), (Items{{"Open Editor", false},
                                                    {"Bypass", true},
                                                    {"Move Earlier", false},
                                                    {"Move Later", true},
                                                    {"Remove", true}}));
  const auto menu = devices.MenuOf(toasty);
  juce::PopupMenu::MenuItemIterator first(menu);
  ASSERT_TRUE(first.next());
  EXPECT_EQ(first.getItem().text, "Toasty");  // As there may be no room for all of it on its key.
  Choose(devices.MenuOf(toasty), "Bypass");
  EXPECT_FALSE(KeyOf(toasty).getToggleState());
  Choose(devices.MenuOf(toasty), "Move Later");
  EXPECT_EQ(Titles(), (std::vector<juce::String>{"Belfry", "Toasty"}));
  EXPECT_EQ(ItemsOf(devices.MenuOf(toasty)), (Items{{"Open Editor", false},
                                                    {"Bypass (ticked)", true},
                                                    {"Move Earlier", true},
                                                    {"Move Later", false},
                                                    {"Remove", true}}));
  Choose(devices.MenuOf(toasty), "Move Earlier");
  EXPECT_EQ(Titles(), (std::vector<juce::String>{"Toasty", "Belfry"}));
  Choose(devices.MenuOf(toasty), "Remove");
  EXPECT_EQ(Titles(), std::vector<juce::String>{"Belfry"});
  EXPECT_EQ(devices.MenuOf(toasty).getNumItems(), 0);
}

TEST_F(DevicesTest, ASidechainThatIsNotHereKeepsWhatItHears) {
  session.SetInstalled({Plugin("Squish")});
  session.AddTrack();
  Choose(devices.Adds(), "Squish");
  const int squish = session.song().tracks[1].effects[0].id;
  session.SetHears(squish, 1);
  bool found = false;
  const auto menu = devices.MenuOf(squish);
  for (juce::PopupMenu::MenuItemIterator each(menu); each.next();) {
    if (!each.getItem().text.startsWith("Sidechain")) continue;
    found = true;
    EXPECT_EQ(each.getItem().text, "Sidechain: Track 1");
    ASSERT_NE(each.getItem().subMenu, nullptr);
    EXPECT_EQ(ItemsOf(*each.getItem().subMenu),
              (Items{{"None", true}, {"Track 1 (ticked)", true}}));
    Choose(*each.getItem().subMenu, "None");
  }
  EXPECT_TRUE(found);
  EXPECT_EQ(session.song().tracks[1].effects[0].hears, 0);
}

TEST_F(DevicesTest, MarksOneThatHasTrouble) {
  session.SetInstalled({Plugin("Toasty")});
  Choose(devices.Adds(), "Toasty");
  session.Edit("one that isn't here", [&](auto& song) {
    song.tracks[0].effects.push_back({99, project::Describe(Plugin("Gone"))});
  });
  EXPECT_EQ(KeyOf(99).getTitle(), "Gone, error");
  session.TurnEffect(99, false);
  EXPECT_EQ(KeyOf(99).getTitle(), "Gone");
}

TEST_F(DevicesTest, AScreenReaderSaysWhatTheyAreOn) {
  EXPECT_EQ(devices.getTitle(), "Track 1 Devices");
  session.Select(engine::kMix);
  EXPECT_EQ(devices.getTitle(), "Main Devices");
  EXPECT_EQ(devices.createAccessibilityHandler()->getRole(), juce::AccessibilityRole::group);
}

TEST_F(DevicesTest, HasRoomForMany) {
  session.SetInstalled({Plugin("Toasty")});
  for (int i = 0; i < 8; ++i) {
    Choose(devices.Adds(), "Toasty");
    for (const auto* const each : devices.getChildren()) {
      if (!each->isVisible()) continue;
      EXPECT_GE(each->getWidth(), 6 * kGrid) << each->getComponentID();
      EXPECT_TRUE(devices.getLocalBounds().contains(each->getBounds()));
      for (const auto* const other : devices.getChildren())
        EXPECT_TRUE(other == each || !other->isVisible() ||
                    !other->getBounds().intersects(each->getBounds()));
    }
  }
}

TEST_F(DevicesTest, HasNothingToAddToWithoutATrack) {
  session.SetInstalled({Plugin("Toasty")});
  Choose(devices.Adds(), "Toasty");
  session.DeleteTrack();
  EXPECT_TRUE(Titles().empty());
  EXPECT_FALSE(KeyOf("add").isEnabled());
  session.Select(engine::kMix);
  EXPECT_TRUE(KeyOf("add").isEnabled());
}

TEST_F(DevicesTest, AnInstrumentMakesATrackIfThereIsNone) {
  session.SetInstalled({Plugin("Moono", true)});
  session.DeleteTrack();
  ASSERT_TRUE(session.song().tracks.empty());
  ASSERT_TRUE(Shows("instrument"));
  dynamic_cast<Device&>(KeyOf("instrument")).clicked(juce::ModifierKeys::leftButtonModifier);
  Choose(shown, "Moono");
  ASSERT_EQ(session.song().tracks.size(), 1u);
  EXPECT_EQ(session.song().tracks[0].instrument->name, "Moono");
}

// Who can't click the right button.
TEST_F(DevicesTest, AScreenReaderOpensTheMenuOfADevice) {
  session.SetInstalled({Plugin("Toasty")});
  Choose(devices.Adds(), "Toasty");
  const int toasty = session.song().tracks[0].effects[0].id;
  const auto reader = dynamic_cast<Device&>(KeyOf(toasty)).createAccessibilityHandler();
  EXPECT_EQ(reader->getRole(), juce::AccessibilityRole::button);
  EXPECT_TRUE(reader->getActions().contains(juce::AccessibilityActionType::press));
  EXPECT_TRUE(reader->getActions().invoke(juce::AccessibilityActionType::showMenu));
  EXPECT_EQ(ItemsOf(shown), ItemsOf(devices.MenuOf(toasty)));
}

TEST_F(DevicesTest, AnInstrumentIsChosenWhereThereIsNone) {
  session.SetInstalled({Plugin("Toasty"), Plugin("Moono", true)});
  auto& key = dynamic_cast<Device&>(KeyOf("instrument"));
  EXPECT_EQ(key.getTitle(), "No Instrument");
  EXPECT_FALSE(key.getToggleState());
  key.clicked(juce::ModifierKeys::leftButtonModifier);
  EXPECT_EQ(ItemsOf(shown), (Items{{"Moono", true}}));
  Choose(shown, "Moono");
  EXPECT_EQ(session.instrument()->name, "Moono");
  EXPECT_EQ(key.getTitle(), "Moono");
  EXPECT_TRUE(key.getToggleState());
}

// As it has no editor to open until it plays, which it can't here.
TEST_F(DevicesTest, ADeviceShowsItsMenuIfItHasNothingElseToShow) {
  session.SetInstalled({Plugin("Toasty"), Plugin("Moono", true)});
  session.SetInstrument(Plugin("Moono", true));
  Choose(devices.Adds(), "Toasty");
  const int toasty = session.song().tracks[0].effects[0].id;
  for (const int button :
       {juce::ModifierKeys::leftButtonModifier, juce::ModifierKeys::rightButtonModifier}) {
    shown = {};
    dynamic_cast<Device&>(KeyOf("instrument")).clicked(button);
    EXPECT_EQ(ItemsOf(shown), (Items{{"Open Editor", false}, {"Replace", true}}));
    shown = {};
    dynamic_cast<Device&>(KeyOf(toasty)).clicked(button);
    EXPECT_EQ(ItemsOf(shown), ItemsOf(devices.MenuOf(toasty)));
  }
}

// As each note that is recorded comes here.
TEST_F(DevicesTest, IsDrawnAgainOnlyIfItHasChanged) {
  session.SetInstalled({Plugin("Toasty")});
  Choose(devices.Adds(), "Toasty");
  audio::testing::Repaints repaints(devices);
  devices.Refresh();
  EXPECT_EQ(repaints.count(), 0);
  session.Edit("renaming", [](auto& song) { song.tracks[0].name = "Lead"; });
  EXPECT_EQ(repaints.count(), 1);
}

}  // namespace
}  // namespace studio
