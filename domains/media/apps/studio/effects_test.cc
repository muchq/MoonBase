#include "domains/media/apps/studio/effects.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <utility>
#include <vector>

#include "domains/media/libs/audio/testing/repaints.h"

namespace studio {
namespace {

using audio::look::kGrid;

class EffectsTest : public ::testing::Test {
 protected:
  EffectsTest() {
    session.on_change = [this] { track.Refresh(), mix.Refresh(); };
    for (auto* const each : {&track, &mix}) {
      each->setLookAndFeel(&look);
      each->setSize(55 * kGrid, 5 * kGrid);
      each->Refresh();
    }
  }
  ~EffectsTest() override {
    session.on_change = [] {};
    for (auto* const each : {&track, &mix}) each->setLookAndFeel(nullptr);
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
  static std::vector<juce::String> Titles(const Effects& of) {
    std::vector<const juce::Component*> keys;
    for (const auto* const each : of.getChildren())
      if (each->getComponentID() != "add") keys.push_back(each);
    std::ranges::sort(keys, {}, [](const auto* key) { return key->getX(); });
    std::vector<juce::String> titles;
    for (const auto* const key : keys) titles.push_back(key->getTitle());
    return titles;
  }
  juce::Button& KeyOf(Effects& of, int effect) {
    auto* const key =
        dynamic_cast<juce::Button*>(of.findChildWithID("effect " + juce::String(effect)));
    EXPECT_NE(key, nullptr) << effect;
    return *key;
  }

  const juce::ScopedJuceInitialiser_GUI juce_;
  audio::look::LookAndFeel look{audio::look::kRust};
  Session session{juce::File("/nonexistent"),
                  juce::File(::testing::TempDir()).getChildFile("Untitled.mqstudio")};
  Effects track{session, Effects::Of::kTrack}, mix{session, Effects::Of::kMix};
};

TEST_F(EffectsTest, OffersWhatIsInstalled) {
  EXPECT_EQ(ItemsOf(track.Adds()), (Items{{"No effects are installed", false}}));
  session.SetInstalled({Plugin("Toasty"), Plugin("Moono", true), Plugin("Belfry")});
  EXPECT_EQ(ItemsOf(track.Adds()), (Items{{"Belfry", true}, {"Toasty", true}}));
}

// What it moves would be the same.
TEST_F(EffectsTest, AddsNoneToWhatMovesOthers) {
  session.SetInstalled({Plugin("Toasty")});
  session.SetMover(true);
  EXPECT_EQ(ItemsOf(track.Adds()), (Items{{"Effects don't change what it moves", false}}));
  EXPECT_EQ(ItemsOf(mix.Adds()), (Items{{"Toasty", true}}));
}

TEST_F(EffectsTest, ShowsThoseOfTheChosenTrackAndTheMix) {
  session.SetInstalled({Plugin("Toasty"), Plugin("Belfry"), Plugin("Quokka")});
  Choose(track.Adds(), "Toasty");
  Choose(track.Adds(), "Belfry");
  Choose(mix.Adds(), "Quokka");
  EXPECT_EQ(Titles(track), (std::vector<juce::String>{"Toasty", "Belfry"}));
  EXPECT_EQ(Titles(mix), std::vector<juce::String>{"Quokka"});
  session.AddTrack();
  EXPECT_TRUE(Titles(track).empty());
  EXPECT_EQ(Titles(mix), std::vector<juce::String>{"Quokka"});
  session.Select(1);
  EXPECT_EQ(Titles(track), (std::vector<juce::String>{"Toasty", "Belfry"}));
  session.New();
  EXPECT_TRUE(Titles(track).empty() && Titles(mix).empty());
}

TEST_F(EffectsTest, EachCanBeBypassedMovedAndRemoved) {
  session.SetInstalled({Plugin("Toasty"), Plugin("Belfry")});
  Choose(track.Adds(), "Toasty");
  Choose(track.Adds(), "Belfry");
  const int toasty = session.song().tracks[0].effects[0].id;
  EXPECT_TRUE(KeyOf(track, toasty).getToggleState());
  // Its editor opens once it plays, which it can't here.
  EXPECT_EQ(ItemsOf(track.MenuOf(toasty)), (Items{{"Open editor", false},
                                                  {"Bypass", true},
                                                  {"Move left", false},
                                                  {"Move right", true},
                                                  {"Remove", true}}));
  const auto menu = track.MenuOf(toasty);
  juce::PopupMenu::MenuItemIterator first(menu);
  ASSERT_TRUE(first.next());
  EXPECT_EQ(first.getItem().text, "Toasty");  // As there may be no room for all of it on its key.
  Choose(track.MenuOf(toasty), "Bypass");
  EXPECT_FALSE(KeyOf(track, toasty).getToggleState());
  Choose(track.MenuOf(toasty), "Move right");
  EXPECT_EQ(Titles(track), (std::vector<juce::String>{"Belfry", "Toasty"}));
  EXPECT_EQ(ItemsOf(track.MenuOf(toasty)), (Items{{"Open editor", false},
                                                  {"Bypass (ticked)", true},
                                                  {"Move left", true},
                                                  {"Move right", false},
                                                  {"Remove", true}}));
  Choose(track.MenuOf(toasty), "Move left");
  EXPECT_EQ(Titles(track), (std::vector<juce::String>{"Toasty", "Belfry"}));
  Choose(track.MenuOf(toasty), "Remove");
  EXPECT_EQ(Titles(track), std::vector<juce::String>{"Belfry"});
  EXPECT_EQ(track.MenuOf(toasty).getNumItems(), 0);
}

TEST_F(EffectsTest, ASidechainThatIsNotHereKeepsWhatItHears) {
  session.SetInstalled({Plugin("Squish")});
  session.AddTrack();
  Choose(track.Adds(), "Squish");
  const int squish = session.song().tracks[1].effects[0].id;
  session.SetHears(squish, 1);
  bool found = false;
  const auto menu = track.MenuOf(squish);
  for (juce::PopupMenu::MenuItemIterator each(menu); each.next();) {
    if (!each.getItem().text.startsWith("Sidechain")) continue;
    found = true;
    EXPECT_EQ(each.getItem().text, "Sidechain hears Track 1");
    ASSERT_NE(each.getItem().subMenu, nullptr);
    EXPECT_EQ(ItemsOf(*each.getItem().subMenu),
              (Items{{"Nothing", true}, {"Track 1 (ticked)", true}}));
    Choose(*each.getItem().subMenu, "Nothing");
  }
  EXPECT_TRUE(found);
  EXPECT_EQ(session.song().tracks[1].effects[0].hears, 0);
}

TEST_F(EffectsTest, MarksOneThatHasTrouble) {
  session.SetInstalled({Plugin("Toasty")});
  Choose(track.Adds(), "Toasty");
  session.Edit("one that isn't here", [&](auto& song) {
    song.tracks[0].effects.push_back({99, project::Describe(Plugin("Gone"))});
  });
  EXPECT_EQ(KeyOf(track, 99).getTitle(), "Gone, which has a problem");
  session.TurnEffect(99, false);
  EXPECT_EQ(KeyOf(track, 99).getTitle(), "Gone");
}

TEST_F(EffectsTest, AScreenReaderSaysWhatTheyAreOn) {
  EXPECT_EQ(mix.getTitle(), "Effects on the mix");
  EXPECT_EQ(track.getTitle(), "Effects on Track 1");
  EXPECT_EQ(mix.createAccessibilityHandler()->getRole(), juce::AccessibilityRole::group);
}

TEST_F(EffectsTest, HasRoomForMany) {
  session.SetInstalled({Plugin("Toasty")});
  for (int i = 0; i < 8; ++i) {
    Choose(mix.Adds(), "Toasty");
    for (const auto* const each : mix.getChildren()) {
      EXPECT_GE(each->getWidth(), 3 * kGrid);
      EXPECT_TRUE(mix.getLocalBounds().contains(each->getBounds()));
      for (const auto* const other : mix.getChildren())
        EXPECT_TRUE(other == each || !other->getBounds().intersects(each->getBounds()));
    }
  }
}

TEST_F(EffectsTest, HasNothingToAddToWithoutATrack) {
  session.SetInstalled({Plugin("Toasty")});
  Choose(mix.Adds(), "Toasty");
  session.DeleteTrack();
  EXPECT_TRUE(Titles(track).empty());
  EXPECT_FALSE(track.findChildWithID("add")->isEnabled());
  EXPECT_TRUE(mix.findChildWithID("add")->isEnabled());
}

// As each note that is recorded comes here.
TEST_F(EffectsTest, IsDrawnAgainOnlyIfItHasChanged) {
  session.SetInstalled({Plugin("Toasty")});
  Choose(track.Adds(), "Toasty");
  audio::testing::Repaints repaints(track);
  track.Refresh();
  EXPECT_EQ(repaints.count(), 0);
  session.Edit("renaming", [](auto& song) { song.tracks[0].name = "Lead"; });
  EXPECT_EQ(repaints.count(), 1);
}

}  // namespace
}  // namespace studio
