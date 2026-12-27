#include "domains/media/libs/audio/ui/look.h"

#include <gtest/gtest.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "domains/media/libs/audio/testing/contrast.h"

namespace audio {
namespace {

using testing::Luminance;

class LookTest : public ::testing::Test {
  juce::ScopedJuceInitialiser_GUI juce_;
};

TEST_F(LookTest, OneLightShadesEverything) {
  const juce::SharedResourcePointer<look::Parts> art;
  // Brightness just inside the top edge, over that just inside the bottom one.
  const auto lit = [](const juce::Image& image, int top, int bottom) {
    const auto at = [&](int y) {
      return Luminance(
          juce::Colours::lightgrey.overlaidWith(image.getPixelAt(image.getWidth() / 2, y)));
    };
    return at(top) / at(bottom);
  };
  EXPECT_GT(lit(art->Dial(look::kDay, 56), 26, 84), 1.2f);   // The cap stands up,
  EXPECT_LT(lit(art->Dial(look::kDay, 56), 2, 109), 0.95f);  // in a well.
  EXPECT_GT(lit(art->Key(look::kDay, 40, 56, false), 21, 90), 1.1f);
  EXPECT_LT(lit(art->Key(look::kDay, 40, 56, true), 24, 90), 0.95f);  // Pressed in.
  EXPECT_GT(lit(art->Handle(88, 24, juce::Colours::purple), 2, 37), 1.5f);
}

TEST_F(LookTest, NoShadowIsCutOff) {
  const juce::SharedResourcePointer<look::Parts> art;
  for (const auto& image :
       {art->Key(look::kDay, 40, 56, false), art->Key(look::kDay, 32, 56, false),
        art->Handle(88, 24, juce::Colours::darkred)}) {
    const int right = image.getWidth() - 1, bottom = image.getHeight() - 1;
    for (int y = 0; y <= bottom; ++y) EXPECT_LT(image.getPixelAt(right, y).getAlpha(), 12) << y;
    for (int x = 0; x <= right; ++x) EXPECT_LT(image.getPixelAt(x, bottom).getAlpha(), 12) << x;
  }
}

TEST_F(LookTest, TextIsTheBundledTypeface) {
  EXPECT_EQ(look::Type().getTypefacePtr()->getName(), "Inter");
}

}  // namespace
}  // namespace audio
