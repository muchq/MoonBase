#include "domains/media/apps/studio/appearance.h"

#include <gtest/gtest.h>

#include "domains/media/libs/audio/ui/controls.h"

namespace studio {
namespace {

namespace look = audio::look;
using Choice = Appearance::Choice;

class AppearanceTest : public ::testing::Test {
 protected:
  AppearanceTest() {
    appearance.is_dark = [this] { return dark; };
    appearance.Refresh();
  }
  static bool IsDark() { return TheTheme().panel == look::kSlate.panel; }

  const juce::ScopedJuceInitialiser_GUI juce_;
  bool dark = true;
  Appearance appearance;
};

TEST_F(AppearanceTest, IsTheSystemsUntilOneIsChosen) {
  EXPECT_EQ(appearance.choice(), Choice::kSystem);
  EXPECT_TRUE(IsDark());
  dark = false;
  appearance.Refresh();
  EXPECT_FALSE(IsDark());
  appearance.Choose(Choice::kDark);
  EXPECT_TRUE(IsDark());
  appearance.Choose(Choice::kLight);
  dark = true;
  appearance.Refresh();
  EXPECT_FALSE(IsDark());
  appearance.Choose(Choice::kSystem);
  EXPECT_TRUE(IsDark());
}

TEST_F(AppearanceTest, IsKeptInWords) {
  for (const auto choice : {Choice::kLight, Choice::kDark, Choice::kSystem}) {
    appearance.Choose(choice);
    const auto kept = appearance.Kept();
    appearance.Choose(Choice::kLight);
    appearance.Restore(kept);
    EXPECT_EQ(appearance.choice(), choice) << kept;
  }
  appearance.Restore("plaid");
  EXPECT_EQ(appearance.choice(), Choice::kSystem);
}

TEST_F(AppearanceTest, ChangesWhatIsOpen) {
  int changes = 0;
  appearance.on_change = [&] { ++changes; };
  look::LookAndFeel outer(TheTheme()), inner(TheTheme());
  juce::Component window, child;
  window.setLookAndFeel(&outer);
  child.setLookAndFeel(&inner);
  window.addAndMakeVisible(child);
  window.setSize(100, 100);
  window.addToDesktop(0);
  appearance.Choose(Choice::kLight);
  EXPECT_EQ(changes, 1);
  for (const auto* const each : {&outer, &inner}) {
    EXPECT_EQ(each->theme().ink, look::kChalk.ink);
    EXPECT_EQ(each->findColour(juce::PopupMenu::textColourId), look::kChalk.ink);
  }
  int choices = 0;
  appearance.on_choice = [&] { ++choices; };
  dark = false;
  appearance.Choose(Choice::kSystem);
  EXPECT_EQ(changes, 1);
  EXPECT_EQ(choices, 1);
  child.setLookAndFeel(nullptr);
  window.setLookAndFeel(nullptr);
}

}  // namespace
}  // namespace studio
