#include "domains/media/apps/studio/choices.h"

#include <gtest/gtest.h>

namespace studio {
namespace {

juce::PluginDescription Plugin(const juce::String& name, const juce::String& maker) {
  juce::PluginDescription plugin;
  plugin.name = name;
  plugin.manufacturerName = maker;
  return plugin;
}

// With what is in its menus after them.
juce::String Texts(const juce::PopupMenu& menu) {
  juce::StringArray texts;
  for (juce::PopupMenu::MenuItemIterator each(menu); each.next();) {
    const auto& item = each.getItem();
    texts.add(item.text + (item.isTicked ? "*" : "") +
              (item.subMenu ? "(" + Texts(*item.subMenu) + ")" : juce::String()));
  }
  return texts.joinIntoString(" ");
}

TEST(ChoicesTest, ThoseOfTheOnlyMakerAreInAMenuToo) {
  const juce::ScopedJuceInitialiser_GUI juce;
  juce::PopupMenu menu;
  juce::String chosen;
  AddPlugins(
      menu, {Plugin("B", "One"), Plugin("A", "One")},
      [](const auto& plugin) { return plugin.name == "A"; },
      [&](const auto& plugin) { chosen = plugin.name; });
  EXPECT_EQ(Texts(menu), "One*(B A*)");
  juce::PopupMenu::MenuItemIterator first(menu, true);
  ASSERT_TRUE(first.next() && first.next());
  first.getItem().action();
  EXPECT_EQ(chosen, "B");
}

TEST(ChoicesTest, EachMakerHasAMenu) {
  const juce::ScopedJuceInitialiser_GUI juce;
  juce::PopupMenu menu;
  AddPlugins(
      menu,
      {Plugin("Ace", "Zebra"), Plugin("Bass", "aardvark"), Plugin("Magpie", "MuchQ"),
       Plugin("Moono", "MuchQ"), Plugin("Nameless", ""), Plugin("Zap", "Zebra")},
      [](const auto& plugin) { return plugin.name == "Zap"; }, [](const auto&) {});
  // Ours first, and those that don't say last.
  EXPECT_EQ(Texts(menu), "MuchQ(Magpie Moono) aardvark(Bass) Zebra*(Ace Zap*) Other(Nameless)");
}

TEST(ChoicesTest, NoneAddNothing) {
  const juce::ScopedJuceInitialiser_GUI juce;
  juce::PopupMenu menu;
  AddPlugins(
      menu, {}, [](const auto&) { return false; }, [](const auto&) {});
  EXPECT_EQ(Texts(menu), "");
}

}  // namespace
}  // namespace studio
