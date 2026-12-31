#include "domains/media/libs/audio/ui/backdrop.h"

#include <gtest/gtest.h>

#include <chrono>
#include <thread>

#include "domains/media/libs/audio/testing/repaints.h"

namespace audio::look {
namespace {

class PanelTest : public ::testing::Test {
 protected:
  static Backdrop::Layout Of(int width, int height = 300) {
    const juce::Rectangle<int> all(width, height);
    return {all, {}, {all.reduced(20)}, {}, 0, all.reduced(40)};
  }
  juce::Image Shown(const Backdrop::Layout& layout) {
    const auto size = layout.editor * kScale;
    juce::Image image(juce::Image::RGB, size.getWidth(), size.getHeight(), true);
    juce::Graphics g(image);
    g.addTransform(juce::AffineTransform::scale(kScale));
    panel.Place(g, layout);
    return image;
  }
  // Within the edge that nothing covers, from this corner of each.
  static bool SameCorner(const juce::Image& one, const juce::Image& other, bool right, bool foot) {
    const auto at = [&](const juce::Image& image, int x, int y) {
      return image.getPixelAt(right ? image.getWidth() - 1 - x : x,
                              foot ? image.getHeight() - 1 - y : y);
    };
    for (int y = 0; y < 38 * kScale; ++y)
      for (int x = 0; x < 38 * kScale; ++x)
        if (at(one, x, y) != at(other, x, y)) return false;
    return true;
  }
  static bool Same(const juce::Image& one, const juce::Image& other) {
    if (one.getBounds() != other.getBounds()) return false;
    for (int y = 0; y < one.getHeight(); ++y)
      for (int x = 0; x < one.getWidth(); ++x)
        if (one.getPixelAt(x, y) != other.getPixelAt(x, y)) return false;
    return true;
  }

  const juce::ScopedJuceInitialiser_GUI juce_;
  Backdrop backdrop{kRust};
  juce::Component face;
  audio::testing::Repaints repaints{face};
  Panel panel{backdrop, face};
};

TEST_F(PanelTest, IsThereAtOnce) {
  EXPECT_TRUE(Same(Shown(Of(400)), backdrop.PageFor(Of(400)).panel));
}

TEST_F(PanelTest, KeepsItsEdgesAsTheyAreWhileTheSizeChanges) {
  const auto before = Shown(Of(400));
  for (const auto& layout : {Of(500, 420), Of(300, 200)}) {
    const auto during = Shown(layout);
    for (const bool right : {false, true})
      for (const bool foot : {false, true})
        EXPECT_TRUE(SameCorner(before, during, right, foot)) << right << foot;
  }
}

TEST_F(PanelTest, IsDrawnAgainOnceTheSizeHasSettled) {
  Shown(Of(400));
  Shown(Of(500));
  EXPECT_TRUE(repaints.Come());
  EXPECT_TRUE(Same(Shown(Of(500)), backdrop.PageFor(Of(500)).panel));
}

TEST_F(PanelTest, NotWhileItStillChanges) {
  Shown(Of(400));
  auto last = juce::Time::getMillisecondCounter();
  for (int width = 410; width < 500; width += 10) {
    Shown(Of(width));
    std::this_thread::sleep_for(std::chrono::milliseconds(Panel::kSettlesMs / 4));
    juce::Timer::callPendingTimersSynchronously();
    // On a busy machine that may have been long enough.
    if (juce::Time::getMillisecondCounter() -
            std::exchange(last, juce::Time::getMillisecondCounter()) >=
        Panel::kSettlesMs)
      return;
    EXPECT_EQ(repaints.count(), 0);
  }
}

TEST_F(PanelTest, NorIfItComesBack) {
  Shown(Of(400));
  Shown(Of(500));
  Shown(Of(400));
  std::this_thread::sleep_for(std::chrono::milliseconds(2 * Panel::kSettlesMs));
  juce::Timer::callPendingTimersSynchronously();
  EXPECT_EQ(repaints.count(), 0);
}

TEST(BackdropTest, LeavesOutWhatIsCovered) {
  const juce::ScopedJuceInitialiser_GUI juce;
  Backdrop backdrop(kRust);
  const juce::Rectangle<int> all(400, 300), covered = all.reduced(40);
  const auto whole = backdrop.PageFor({all, {}, {all.reduced(20)}, {}}).panel;
  const auto part = backdrop.PageFor({all, {}, {all.reduced(20)}, {}, 0, covered}).panel;
  int differ = 0;
  for (int y = 0; y < whole.getHeight(); ++y)
    for (int x = 0; x < whole.getWidth(); ++x) {
      if (whole.getPixelAt(x, y) == part.getPixelAt(x, y)) continue;
      ++differ;
      ASSERT_TRUE((covered * kScale).contains(x, y)) << x << " " << y;
    }
  EXPECT_GT(differ, 0);
}

}  // namespace
}  // namespace audio::look
