#include "domains/media/libs/audio/ui/backdrop.h"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <future>
#include <system_error>
#include <thread>
#include <utility>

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
  // As it is once it has been drawn.
  juce::Image Drawn(const Backdrop::Layout& layout) {
    Shown(layout);
    EXPECT_TRUE(repaints.Come());
    return Shown(layout);
  }
  static void Wait() {
    std::this_thread::sleep_for(std::chrono::milliseconds(2 * Panel::kSettlesMs));
    juce::Timer::callPendingTimersSynchronously();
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

TEST_F(PanelTest, IsPlainUntilItIsDrawn) {
  const auto plain = Shown(Of(400));
  EXPECT_EQ(plain.getPixelAt(5, 5), kRust.card);
  EXPECT_EQ(plain.getPixelAt(799, 599), kRust.card);
  EXPECT_TRUE(repaints.Come());
  EXPECT_TRUE(Same(Shown(Of(400)), backdrop.PageFor(Of(400)).panel));
}

TEST_F(PanelTest, AFlatOneIsThereAtOnce) {
  const Backdrop flat(kSlate);
  Panel its(flat, face);
  for (const int width : {400, 500}) {
    juce::Image image(juce::Image::RGB, width, 300, true);
    juce::Graphics g(image);
    its.Place(g, Of(width));
    EXPECT_EQ(image.getPixelAt(5, 5), kSlate.panel);
    EXPECT_EQ(image.getPixelAt(width - 30, 150), kSlate.well);  // Its card.
    EXPECT_EQ(image.getPixelAt(width - 5, 295), kSlate.panel);
  }
}

TEST_F(PanelTest, KeepsItsEdgesAsTheyAreWhileTheSizeChanges) {
  const auto before = Drawn(Of(400));
  for (const auto& layout : {Of(500, 420), Of(300, 200)}) {
    const auto during = Shown(layout);
    for (const bool right : {false, true})
      for (const bool foot : {false, true})
        EXPECT_TRUE(SameCorner(before, during, right, foot)) << right << foot;
  }
}

TEST_F(PanelTest, IsDrawnAgainOnceTheSizeHasSettled) {
  Drawn(Of(400));
  EXPECT_TRUE(Same(Drawn(Of(500)), backdrop.PageFor(Of(500)).panel));
}

TEST_F(PanelTest, NotWhileItStillChanges) {
  std::atomic<int> drawings = 0;
  Backdrop counts(kRust, [&] {
    ++drawings;
    return juce::Image(juce::Image::RGB, 40, 90, true);
  });
  Panel its(counts, face);
  juce::Image image(juce::Image::RGB, 100, 100, true);
  juce::Graphics g(image);
  its.Place(g, Of(400));
  EXPECT_TRUE(repaints.Come());
  auto last = juce::Time::getMillisecondCounter();
  for (int width = 410; width < 500; width += 10) {
    its.Place(g, Of(width));
    std::this_thread::sleep_for(std::chrono::milliseconds(Panel::kSettlesMs / 4));
    juce::Timer::callPendingTimersSynchronously();
    // On a busy machine that may have been long enough.
    const auto now = juce::Time::getMillisecondCounter();
    if (now - std::exchange(last, now) >= Panel::kSettlesMs) return;
    EXPECT_EQ(drawings, 1);
  }
}

TEST_F(PanelTest, NorIfItComesBack) {
  Drawn(Of(400));
  const int before = repaints.count();
  Shown(Of(500));
  Shown(Of(400));
  Wait();
  EXPECT_EQ(repaints.count(), before);
}

// As a big one takes a second or more, and the player may want to stop the song.
TEST_F(PanelTest, NothingWaitsWhileItIsDrawn) {
  std::promise<void> go;
  std::atomic<int> started = 0;
  std::atomic<bool> waited_for = false;
  Backdrop slow(kRust, [&, may = go.get_future().share()] {
    ++started;
    if (may.wait_for(std::chrono::seconds(5)) == std::future_status::timeout) waited_for = true;
    return juce::Image(juce::Image::RGB, 40, 90, true);
  });
  Panel its(slow, face);
  juce::Image image(juce::Image::RGB, 100, 100, true);
  juce::Graphics g(image);
  its.Place(g, Of(400));
  its.Place(g, Of(500));
  for (int i = 0; i < 1000 && started == 0; ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    juce::Timer::callPendingTimersSynchronously();
  }
  its.Place(g, Of(600));
  Wait();
  EXPECT_FALSE(waited_for);
  EXPECT_EQ(started, 1);  // One at a time.
  EXPECT_EQ(repaints.count(), 0);
  go.set_value();
  EXPECT_TRUE(repaints.Come());
  EXPECT_EQ(started, 2);  // That size, but none that it only passed.
  Wait();
  EXPECT_EQ(repaints.count(), 1);
}

TEST_F(PanelTest, TriesAgainIfThereIsNoThread) {
  int tries = 0;
  const auto start = panel.start;
  panel.start = [&](auto draw) {
    if (++tries < 3)
      throw std::system_error(std::make_error_code(std::errc::resource_unavailable_try_again));
    return start(std::move(draw));
  };
  EXPECT_TRUE(Same(Drawn(Of(400)), backdrop.PageFor(Of(400)).panel));
  EXPECT_EQ(tries, 3);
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
