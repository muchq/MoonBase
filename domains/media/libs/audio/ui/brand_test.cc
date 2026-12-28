#include "domains/media/libs/audio/ui/brand.h"

#include <gtest/gtest.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace audio {
namespace {

constexpr int kSide = 96;

// How much of an area a mark covers, 0..1, counting its unlit part for less.
float Cover(const juce::Image& picture, juce::Rectangle<int> area) {
  float sum = 0.0f;
  for (int y = area.getY(); y < area.getBottom(); ++y)
    for (int x = area.getX(); x < area.getRight(); ++x)
      sum += picture.getPixelAt(x, y).getFloatAlpha();
  return sum / static_cast<float>(area.getWidth() * area.getHeight());
}

juce::Image Drawn(const Sketch& mark) {
  juce::Image picture(juce::Image::ARGB, kSide, kSide, true);
  juce::Graphics g(picture);
  g.setColour(juce::Colours::white);
  mark(g, picture.getBounds());
  return picture;
}

juce::Image Drawn(float lit) { return Drawn(Phases({{{0.5f, 0.5f}, 0.5f, lit}})); }

TEST(PhasesTest, MoreOfAFullerMoonIsLit) {
  const juce::Rectangle<int> all(kSide, kSide);
  float before = 0.0f;
  for (const float lit : {0.0f, 0.25f, 0.5f, 0.75f, 1.0f}) {
    const float cover = Cover(Drawn(lit), all);
    EXPECT_GT(cover, before + 0.05f) << lit;
    before = cover;
  }
  EXPECT_NEAR(before, juce::MathConstants<float>::pi / 4.0f, 0.01f);  // The whole disc.
}

TEST(PhasesTest, TheLightIsFromTheUpperLeft) {
  const auto half = Drawn(0.5f);
  const juce::Rectangle<int> corner(kSide / 2, kSide / 2);
  const float lit = Cover(half, corner);
  EXPECT_GT(lit, 1.2f * Cover(half, corner.translated(0, kSide / 2)));
  EXPECT_GT(lit, 1.2f * Cover(half, corner.translated(kSide / 2, 0)));
  EXPECT_GT(lit, 1.5f * Cover(half, corner.translated(kSide / 2, kSide / 2)));
}

TEST(PhasesTest, EachMoonGoesWhereItSays) {
  const auto picture = Drawn(Phases({{{0.25f, 0.25f}, 0.2f, 1.0f}, {{0.75f, 0.75f}, 0.2f, 1.0f}}));
  EXPECT_EQ(picture.getPixelAt(kSide / 4, kSide / 4).getAlpha(), 255);
  EXPECT_EQ(picture.getPixelAt(3 * kSide / 4, 3 * kSide / 4).getAlpha(), 255);
  EXPECT_EQ(picture.getPixelAt(kSide / 2, kSide / 2).getAlpha(), 0);
}

}  // namespace
}  // namespace audio
