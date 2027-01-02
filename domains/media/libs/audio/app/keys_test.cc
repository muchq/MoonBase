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

TEST_F(KeysTest, AFlatOneIsAllPiano) {
  look::Backdrop backdrop(look::kSlate);
  Keys keys(held, backdrop, [] {}, {});
  keys.setSize(900, 9 * look::kGrid);
  auto& piano = *keys.findChildWithID("piano");
  const auto &lower = *keys.findChildWithID("octave down"),
             &higher = *keys.findChildWithID("octave up");
  EXPECT_FALSE(keys.findChildWithID("app settings")->isVisible());
  EXPECT_EQ(piano.getBounds(),
            keys.getLocalBounds().reduced(look::kGrid).withRight(lower.getX() - look::kGrid));
  EXPECT_EQ(lower.getRight(), higher.getX());
  const auto shown = Paint(keys);
  EXPECT_EQ(shown.getPixelAt(0, 0), look::kSlate.panel);
  EXPECT_EQ(Keys::ColoursOf(look::kSlate, true, false).key, look::kSlate.edge);
  const auto keyed = Paint(piano);
  EXPECT_EQ(keyed.getPixelAt(12, keyed.getHeight() - 24), look::kSlate.ink);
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

TEST_F(KeysTest, TheLettersAreFreeOnceTheyPlayNothing) {
  look::Backdrop backdrop(look::kRust);
  Keys keys(held, backdrop, [] {});
  keys.setSize(900, Keys::kHeight);
  const auto before = Paint(*keys.findChildWithID("piano"));
  keys.is_down = [](const juce::KeyPress& key) { return key.getKeyCode() == 'a'; };
  keys.keyStateChanged(true, nullptr);
  ASSERT_TRUE(held.isNoteOn(Keys::kTypedChannel, keys.octave()));
  keys.Type(false);
  EXPECT_FALSE(keys.holding());
  EXPECT_FALSE(keys.keyPressed({'a', 0, 0}, nullptr));
  EXPECT_FALSE(keys.keyStateChanged(true, nullptr));
  EXPECT_FALSE(keys.holding());
  // Their names are gone from the piano.
  const auto after = Paint(*keys.findChildWithID("piano"));
  bool same = true;
  for (int y = 0; y < before.getHeight(); ++y)
    for (int x = 0; x < before.getWidth(); ++x)
      same = same && before.getPixelAt(x, y) == after.getPixelAt(x, y);
  EXPECT_FALSE(same);
  keys.Type(true);
  EXPECT_FALSE(keys.keyStateChanged(true, nullptr));
  EXPECT_FALSE(keys.holding());  // As it was down already.
  EXPECT_TRUE(keys.keyPressed({'a', 0, 0}, nullptr));
}

TEST_F(KeysTest, AnOctaveKeyThatCameUpMeanwhileWorksAtOnce) {
  look::Backdrop backdrop(look::kRust);
  Keys keys(held, backdrop, [] {});
  const int octave = keys.octave();
  bool down = true;
  keys.is_down = [&](const juce::KeyPress& key) { return down && key.getKeyCode() == 'x'; };
  keys.keyStateChanged(true, nullptr);
  EXPECT_EQ(keys.octave(), octave + 12);
  keys.Type(false);
  down = false;
  keys.keyStateChanged(false, nullptr);
  keys.Type(true);
  down = true;
  keys.keyStateChanged(true, nullptr);
  EXPECT_EQ(keys.octave(), octave + 24);
}

// Or a z held meanwhile would change the octave late.
TEST_F(KeysTest, AKeyHeldAsTheyPlayAgainIsNotPressedThen) {
  look::Backdrop backdrop(look::kRust);
  Keys keys(held, backdrop, [] {});
  const int octave = keys.octave();
  keys.Type(false);
  bool down = true;
  keys.is_down = [&](const juce::KeyPress& key) { return down && key.getKeyCode() == 'x'; };
  keys.keyStateChanged(true, nullptr);
  EXPECT_EQ(keys.octave(), octave);
  keys.Type(true);
  keys.keyStateChanged(true, nullptr);
  EXPECT_EQ(keys.octave(), octave);
  down = false;
  keys.keyStateChanged(false, nullptr);
  down = true;
  keys.keyStateChanged(true, nullptr);
  EXPECT_EQ(keys.octave(), octave + 12);
}

}  // namespace
}  // namespace audio
