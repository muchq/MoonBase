#include "domains/media/apps/studio/slots.h"

#include <gtest/gtest.h>

#include <memory>
#include <utility>
#include <vector>

#include "domains/media/libs/engine/mix.h"

namespace studio {
namespace {

class SlotsTest : public ::testing::Test {
 protected:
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
  std::vector<juce::String> Effects(int track) const {
    std::vector<juce::String> names;
    for (const auto& effect : *project::EffectsOf(session.song(), track))
      names.push_back(effect.plugin.name);
    return names;
  }
  // What is under an item of a menu.
  static const juce::PopupMenu& Under(const juce::PopupMenu& menu, const juce::String& text) {
    static const juce::PopupMenu kNone;
    for (juce::PopupMenu::MenuItemIterator each(menu); each.next();)
      if (each.getItem().text == text && each.getItem().subMenu) return *each.getItem().subMenu;
    ADD_FAILURE() << "no " << text;
    return kNone;
  }
  static const juce::PopupMenu& Ours(const juce::PopupMenu& menu) { return Under(menu, "MuchQ"); }

  const juce::ScopedJuceInitialiser_GUI juce_;
  Session session{juce::File("/nonexistent"),
                  juce::File(::testing::TempDir()).getChildFile("Untitled.mqstudio")};
};

TEST_F(SlotsTest, OffersWhatIsInstalled) {
  EXPECT_EQ(ItemsOf(EffectsMenu(session, 1)), (Items{{"Scanning plug-ins", false}}));
  session.SetInstalled({Plugin("Toasty"), Plugin("Moono", true)}, true);
  EXPECT_EQ(ItemsOf(EffectsMenu(session, 1)),
            (Items{{"MuchQ", true}, {"Scanning plug-ins", false}}));
  EXPECT_EQ(ItemsOf(InstrumentMenu(session, 1)),
            (Items{{"MuchQ", true}, {"Scanning plug-ins", false}}));
  session.SetInstalled({});
  EXPECT_EQ(ItemsOf(EffectsMenu(session, 1)), (Items{{"No effects found", false}}));
  session.SetInstalled({Plugin("Toasty"), Plugin("Moono", true), Plugin("Belfry")});
  EXPECT_EQ(ItemsOf(Ours(EffectsMenu(session, 1))), (Items{{"Belfry", true}, {"Toasty", true}}));
  EXPECT_EQ(ItemsOf(Ours(InstrumentMenu(session, 1))), (Items{{"Moono", true}}));
  Choose(Ours(InstrumentMenu(session, 1)), "Moono");
  EXPECT_EQ(ItemsOf(InstrumentMenu(session, 1)),
            (Items{{"Open Editor", false}, {"Replace", true}}));
}

// What it moves would be the same.
TEST_F(SlotsTest, AddsNoneToWhatMovesOthers) {
  session.SetInstalled({Plugin("Toasty")});
  session.SetMover(true);
  EXPECT_EQ(ItemsOf(EffectsMenu(session, 1)),
            (Items{{"Not available on modulator tracks", false}}));
  EXPECT_EQ(ItemsOf(Ours(EffectsMenu(session, engine::kMix))), (Items{{"Toasty", true}}));
}

TEST_F(SlotsTest, EachEffectCanBeBypassedMovedAndRemoved) {
  session.SetInstalled({Plugin("Toasty"), Plugin("Belfry")});
  Choose(Ours(EffectsMenu(session, 1)), "Toasty");
  Choose(Ours(EffectsMenu(session, 1)), "Belfry");
  const int toasty = session.song().tracks[0].effects[0].id;
  const auto menu = [&] { return EffectMenu(session, toasty); };
  // Its editor opens once it plays, which it can't here.
  EXPECT_EQ(ItemsOf(menu()), (Items{{"Open Editor", false},
                                    {"Bypass", true},
                                    {"Move Earlier", false},
                                    {"Move Later", true},
                                    {"Remove", true}}));
  Choose(menu(), "Bypass");
  EXPECT_FALSE(session.song().tracks[0].effects[0].on);
  Choose(menu(), "Move Later");
  EXPECT_EQ(Effects(1), (std::vector<juce::String>{"Belfry", "Toasty"}));
  EXPECT_EQ(ItemsOf(menu()), (Items{{"Open Editor", false},
                                    {"Bypass (ticked)", true},
                                    {"Move Earlier", true},
                                    {"Move Later", false},
                                    {"Remove", true}}));
  Choose(menu(), "Move Earlier");
  EXPECT_EQ(Effects(1), (std::vector<juce::String>{"Toasty", "Belfry"}));
  Choose(menu(), "Remove");
  EXPECT_EQ(Effects(1), std::vector<juce::String>{"Belfry"});
  EXPECT_EQ(menu().getNumItems(), 0);
}

// Where there is one slot for them all.
TEST_F(SlotsTest, AllTheEffectsOfATrackAreInOneMenu) {
  session.SetInstalled({Plugin("Toasty"), Plugin("Belfry")});
  EXPECT_EQ(ItemsOf(Ours(ChainMenu(session, 1))), (Items{{"Belfry", true}, {"Toasty", true}}));
  Choose(Ours(ChainMenu(session, 1)), "Toasty");
  Choose(Ours(Under(ChainMenu(session, 1), "Add Effect")), "Belfry");
  const auto menu = ChainMenu(session, 1);
  EXPECT_EQ(ItemsOf(menu), (Items{{"Toasty", true}, {"Belfry", true}, {"Add Effect", true}}));
  Choose(Under(menu, "Belfry"), "Remove");
  EXPECT_EQ(Effects(1), std::vector<juce::String>{"Toasty"});
  session.TurnEffect(session.song().tracks[0].effects[0].id, false);
  EXPECT_EQ(ItemsOf(ChainMenu(session, 1))[0].first, "Toasty (bypassed)");
  session.Edit("one that isn't here", [](auto& song) {
    song.tracks[0].effects = {{99, project::Describe(Plugin("Gone"))}};
  });
  EXPECT_EQ(ItemsOf(ChainMenu(session, 1))[0].first, "Gone (error)");
}

TEST_F(SlotsTest, ASidechainThatIsNotHereKeepsWhatItHears) {
  session.SetInstalled({Plugin("Squish")});
  session.AddTrack();
  Choose(Ours(EffectsMenu(session, session.track())), "Squish");
  const int squish = session.song().tracks[1].effects[0].id;
  session.SetHears(squish, 1);
  bool found = false;
  const auto menu = EffectMenu(session, squish);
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

// As the next song may have tracks by the same numbers.
TEST_F(SlotsTest, AMenuClosesWithWhatItIsOf) {
  auto slot = std::make_unique<juce::Component>();
  const auto options = Beside(slot.get());
  EXPECT_EQ(options.getTargetComponent(), slot.get());
  EXPECT_FALSE(options.hasWatchedComponentBeenDeleted());
  slot.reset();
  EXPECT_TRUE(options.hasWatchedComponentBeenDeleted());
}

// Who can't click the right button.
TEST_F(SlotsTest, AScreenReaderOpensTheMenuOfADevice) {
  int opened = 0;
  Device slot("slot", [] { return true; }, [&](Device&) { ++opened; });
  slot.Show("Toasty", true, true);
  EXPECT_EQ(slot.getTitle(), "Toasty, error");
  const auto reader = slot.createAccessibilityHandler();
  EXPECT_EQ(reader->getRole(), juce::AccessibilityRole::button);
  EXPECT_TRUE(reader->getActions().contains(juce::AccessibilityActionType::press));
  EXPECT_TRUE(reader->getActions().invoke(juce::AccessibilityActionType::showMenu));
  EXPECT_EQ(opened, 1);
}

TEST_F(SlotsTest, ADeviceShowsItsMenuIfItHasNothingElseToShow) {
  bool opens = true;
  int menus = 0;
  Device slot("slot", [&] { return opens; }, [&](Device&) { ++menus; });
  slot.clicked(juce::ModifierKeys::leftButtonModifier);
  EXPECT_EQ(menus, 0);
  slot.clicked(juce::ModifierKeys::rightButtonModifier);
  EXPECT_EQ(menus, 1);
  opens = false;
  slot.clicked(juce::ModifierKeys::leftButtonModifier);
  EXPECT_EQ(menus, 2);
}

TEST_F(SlotsTest, AModulatorsMenuHasEachMakerOnce) {
  auto theirs = Plugin("Wobble");
  theirs.manufacturerName = "Somebody";
  session.SetInstalled({Plugin("Moono", true), Plugin("Belfry"), theirs});
  session.SetMover(true);
  EXPECT_EQ(ItemsOf(InstrumentsMenu(session, 1)), (Items{{"MuchQ", true}, {"Somebody", true}}));
}

}  // namespace
}  // namespace studio
