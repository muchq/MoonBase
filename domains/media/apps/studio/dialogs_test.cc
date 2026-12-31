#include "domains/media/apps/studio/dialogs.h"

#include <gtest/gtest.h>

#include <functional>
#include <utility>

#include "domains/media/libs/engine/testing/screen.h"

namespace studio {
namespace {

class DialogsTest : public ::testing::Test, private juce::Timer {
 protected:
  // Runs the message loop until `so`, or for ten seconds.
  void RunUntil(std::function<bool()> so) {
    so_ = std::move(so);
    startTimer(20);
    juce::MessageManager::getInstance()->runDispatchLoop();
    stopTimer();
    EXPECT_LT(ticks_, 500);
  }
  bool Shows() { return screen_.Shows("MuchQ Studio"); }
  void Show() {
    dialogs.ShowProgress("Exporting Song", progress, [this] {
      ++cancelled;
      dialogs.EndProgress();
    });
  }

  engine::testing::Screen screen_;
  const juce::ScopedJuceInitialiser_GUI juce_;
  ScreenDialogs dialogs;
  double progress = 0.5;
  int cancelled = 0;

 private:
  void timerCallback() override {
    if (!so_() && ++ticks_ < 500) return;
    juce::MessageManager::getInstance()->stopDispatchLoop();
  }

  std::function<bool()> so_;
  int ticks_ = 0;
};

TEST_F(DialogsTest, EscapeCancelsWhatIsUnderWay) {
  Show();
  RunUntil([&] {
    if (Shows()) screen_.Press("MuchQ Studio", "Escape");
    return cancelled > 0;
  });
  EXPECT_EQ(cancelled, 1);
}

// Which is a key of the player's too, so it may be meant for that.
TEST_F(DialogsTest, ReturnCancelsNothing) {
  Show();
  int after = 0;
  RunUntil([&] {
    if (Shows() && after < 10) screen_.Press("MuchQ Studio", "Return");
    return Shows() && ++after > 20;
  });
  EXPECT_EQ(cancelled, 0);
}

TEST_F(DialogsTest, WhatHasEndedIsNotCancelled) {
  Show();
  bool ended = false;
  int after = 0;
  RunUntil([&] {
    if (Shows() && !std::exchange(ended, true)) dialogs.EndProgress();
    return ended && ++after > 10;
  });
  EXPECT_FALSE(Shows());
  EXPECT_EQ(cancelled, 0);
}

}  // namespace
}  // namespace studio
