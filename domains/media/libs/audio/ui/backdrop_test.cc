#include "domains/media/libs/audio/ui/backdrop.h"

#include <gtest/gtest.h>

#include <chrono>
#include <thread>

namespace audio::look {
namespace {

class PanelTest : public ::testing::Test {
 protected:
  // Counts how often what it is of is asked to draw itself again.
  struct Count final : juce::CachedComponentImage {
    explicit Count(int& of) : repaints(of) {}
    int& repaints;
    void paint(juce::Graphics&) override {}
    bool invalidateAll() override { return ++repaints, true; }
    bool invalidate(const juce::Rectangle<int>&) override { return invalidateAll(); }
    void releaseResources() override {}
  };
  PanelTest() {
    face.setSize(400, 300);
    face.setVisible(true);
    panel.now = [this] { return time; };
    face.setCachedComponentImage(new Count(repaints));  // Which it deletes.
    repaints = 0;
  }

  static Backdrop::Layout Of(int width) {
    const juce::Rectangle<int> all(width, 300);
    return {all, {}, {all.reduced(20)}, {}};
  }
  void Wait(juce::uint32 ms) {
    time += ms;
    panel.Tick();
  }

  const juce::ScopedJuceInitialiser_GUI juce_;
  const Backdrop backdrop{kRust};
  int repaints = 0;
  juce::uint32 time = 1000;
  juce::Component face;
  Panel panel{backdrop, face};
};

TEST_F(PanelTest, IsThereAtOnce) {
  EXPECT_EQ(panel.For(Of(400)).getWidth(), 400 * kScale);
  Wait(Panel::kSettlesMs);
  EXPECT_EQ(repaints, 0);  // As nothing has changed.
}

TEST_F(PanelTest, IsDrawnAgainOnceTheSizeHasSettled) {
  const auto first = panel.For(Of(400));
  EXPECT_EQ(panel.For(Of(500)), first);
  Wait(Panel::kSettlesMs - 1);
  EXPECT_EQ(panel.For(Of(500)), first);
  EXPECT_EQ(repaints, 0);
  Wait(1);
  EXPECT_EQ(repaints, 1);
  const auto second = panel.For(Of(500));
  EXPECT_EQ(second.getWidth(), 500 * kScale);
  Wait(Panel::kSettlesMs);
  EXPECT_EQ(repaints, 1);
  EXPECT_EQ(panel.For(Of(500)), second);
}

TEST_F(PanelTest, NotWhileItStillChanges) {
  const auto first = panel.For(Of(400));
  for (int width = 410; width < 450; width += 10) {
    EXPECT_EQ(panel.For(Of(width)), first);
    Wait(Panel::kSettlesMs - 1);
  }
  EXPECT_EQ(repaints, 0);
}

TEST_F(PanelTest, NorIfItComesBack) {
  const auto first = panel.For(Of(400));
  panel.For(Of(500));
  EXPECT_EQ(panel.For(Of(400)), first);
  Wait(Panel::kSettlesMs);
  EXPECT_EQ(repaints, 0);
  EXPECT_EQ(panel.For(Of(400)), first);
}

TEST_F(PanelTest, TicksByItselfUntilItHasSettled) {
  int ticks = 0;
  panel.For(Of(400));
  panel.For(Of(500));
  panel.now = [&] { return ++ticks, time + Panel::kSettlesMs; };
  const auto run = [&](int times) {
    for (int i = 0; i < times && repaints == 0; ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
      juce::Timer::callPendingTimersSynchronously();
    }
  };
  run(1000);
  EXPECT_EQ(repaints, 1);
  repaints = ticks = 0;
  run(2 * Panel::kSettlesMs / 10);
  EXPECT_EQ(ticks, 0);
}

}  // namespace
}  // namespace audio::look
