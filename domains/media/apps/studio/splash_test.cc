#include "domains/media/apps/studio/splash.h"

#include <gtest/gtest.h>

namespace studio {
namespace {

class SplashTest : public ::testing::Test {
 protected:
  juce::Image Drawn() { return splash.createComponentSnapshot(splash.getLocalBounds(), true, 1); }
  // How much of it is as bright as the bar.
  int Lit() {
    const auto picture = Drawn();
    const auto lit = audio::look::kSlate.blue;
    int count = 0;
    for (int x = 0; x < picture.getWidth(); ++x)
      for (int y = Splash::kHeight / 2; y < picture.getHeight(); ++y)
        count += picture.getPixelAt(x, y) == lit;
    return count;
  }

  const juce::ScopedJuceInitialiser_GUI juce_;
  int goes_on = 0;
  Splash splash{[this] { ++goes_on; }};
};

TEST_F(SplashTest, SaysHowFarItIsAndWhatItOpens) {
  EXPECT_EQ(splash.getTitle(), "Scanning plug-ins");
  splash.Show({.at = {"/Library/Audio/Plug-Ins/VST3"}, .done = 0, .all = 0});
  EXPECT_EQ(splash.getTitle(), "Scanning plug-ins");
  EXPECT_EQ(splash.getDescription(), "");
  splash.Show({.at = {"/a/Moono.vst3", "/a/Dragonfly Hall.vst3"}, .done = 41, .all = 310});
  EXPECT_EQ(splash.getTitle(), "Scanning plug-ins, 42 of 310");
  EXPECT_EQ(splash.getDescription(), "Dragonfly Hall");
  splash.Show({.at = {"/a/Last.vst3"}, .done = 310, .all = 310});
  EXPECT_EQ(splash.getTitle(), "Scanning plug-ins, 310 of 310");
}

TEST_F(SplashTest, ItsBarGrows) {
  splash.Show({.at = {"/a/One.vst3"}, .done = 1, .all = 10});
  const int little = Lit();
  splash.Show({.at = {"/a/One.vst3"}, .done = 9, .all = 10});
  EXPECT_GT(little, 0);
  EXPECT_GT(Lit(), 5 * little);
}

TEST_F(SplashTest, ItsKeyAndReturnAndEscapeGoOnWithout) {
  dynamic_cast<juce::Button&>(*splash.findChildWithID("go on")).onClick();
  EXPECT_EQ(goes_on, 1);
  EXPECT_TRUE(splash.keyPressed(juce::KeyPress(juce::KeyPress::returnKey)));
  EXPECT_TRUE(splash.keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)));
  EXPECT_EQ(goes_on, 3);
  EXPECT_FALSE(splash.keyPressed(juce::KeyPress('a')));
  EXPECT_EQ(goes_on, 3);
}

}  // namespace
}  // namespace studio
