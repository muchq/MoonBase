#include "domains/media/libs/audio/app/keys.h"

#include <gtest/gtest.h>

#include "domains/media/libs/audio/testing/repaints.h"

namespace audio {
namespace {

juce::Image Picture() {
  juce::Image image(juce::Image::RGB, 40, 90, true);
  for (int y = 0; y < 90; ++y)
    for (int x = 0; x < 40; ++x) image.setPixelAt(x, y, juce::Colour::fromRGB(6 * x, 2 * y, 90));
  return image;
}

juce::Image Paint(juce::Component& component) {
  juce::Image image(juce::Image::RGB, component.getWidth() * look::kScale,
                    component.getHeight() * look::kScale, true);
  juce::Graphics g(image);
  g.addTransform(juce::AffineTransform::scale(look::kScale));
  component.paint(g);
  return image;
}

struct KeysTest : ::testing::Test {
  const juce::ScopedJuceInitialiser_GUI juce_;
  juce::MidiKeyboardState held;
};

// So that one goes on from the editor above.
TEST_F(KeysTest, HasTheFootOfThePicture) {
  look::Backdrop backdrop(look::kRust, Picture);
  Keys keys(held, backdrop, [] {});
  keys.setSize(900, Keys::kHeight);
  audio::testing::Repaints repaints(keys);
  Paint(keys);
  EXPECT_TRUE(repaints.Come());
  const auto shown = Paint(keys);
  const juce::Rectangle<int> all(900, 600);
  const auto whole = backdrop.PageFor({all, all.reduced(200), {}, {}}).panel;
  // At its left, where there is only that.
  for (int y = 8; y < shown.getHeight() - 8; ++y)
    ASSERT_EQ(shown.getPixelAt(8, y),
              whole.getPixelAt(8, whole.getHeight() - shown.getHeight() + y))
        << y;
}

TEST_F(KeysTest, IsDrawnAgainForAnotherWidth) {
  look::Backdrop backdrop(look::kRust);
  Keys keys(held, backdrop, [] {});
  keys.setSize(900, Keys::kHeight);
  audio::testing::Repaints repaints(keys);
  Paint(keys);
  EXPECT_TRUE(repaints.Come());
  keys.setSize(1000, Keys::kHeight);
  Paint(keys);
  EXPECT_TRUE(repaints.Come());
}

}  // namespace
}  // namespace audio
