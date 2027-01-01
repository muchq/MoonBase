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

TEST(ChoicesTest, AFewAreInOneMenu) {
  const juce::ScopedJuceInitialiser_GUI juce;
  juce::PopupMenu menu;
  juce::String chosen;
  AddPlugins(
      menu, {Plugin("B", "One"), Plugin("A", "Two")},
      [](const auto& plugin) { return plugin.name == "A"; },
      [&](const auto& plugin) { chosen = plugin.name; });
  EXPECT_EQ(Texts(menu), "B A*");
  juce::PopupMenu::MenuItemIterator first(menu);
  ASSERT_TRUE(first.next());
  first.getItem().action();
  EXPECT_EQ(chosen, "B");
}

TEST(ChoicesTest, ManyAreInAMenuOfEachMakers) {
  const juce::ScopedJuceInitialiser_GUI juce;
  juce::Array<juce::PluginDescription> plugins{Plugin("Ours", "MuchQ")};
  juce::String lots;
  for (int i = 0; i < kMostInOneMenu; ++i) {
    plugins.add(Plugin("L" + juce::String(i), "Lots"));
    lots << (i == 0 ? "L" : " L") << i << (i == 1 ? "*" : "");
  }
  plugins.add(Plugin("Nameless", ""));
  plugins.add(Plugin("Bass", "aardvark"));
  plugins.add(Plugin("Ours too", "MuchQ"));
  juce::PopupMenu menu;
  AddPlugins(
      menu, plugins, [](const auto& plugin) { return plugin.name == "L1"; }, [](const auto&) {});
  // The first maker stays there, as it is ours.
  EXPECT_EQ(Texts(menu),
            "MuchQ(Ours Ours too) aardvark(Bass) Lots*(" + lots + ") Others(Nameless)");
}

}  // namespace
}  // namespace studio
