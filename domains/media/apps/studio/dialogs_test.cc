#include "domains/media/apps/studio/dialogs.h"

#include <gtest/gtest.h>

#include <cstdlib>
#include <functional>
#include <string>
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

// Each button in turn is the one that Return is for.
class AnswerTest : public DialogsTest, public ::testing::WithParamInterface<int> {};
INSTANTIATE_TEST_SUITE_P(Buttons, AnswerTest, ::testing::Values(0, 1, 2));

TEST_P(AnswerTest, ReturnPressesItHoweverLongItIsHeld) {
  int answered = -1, ticks = 0;
  dialogs.Ask("Recover?", {"Discard", "Recover", "Cancel"}, GetParam(),
              [&](int button) { answered = button; });
  RunUntil([&] {
    if (juce::Component::getCurrentlyFocusedComponent() == nullptr && ticks == 0) return false;
    if (++ticks == 1) screen_.Hold("Return", true);
    if (ticks == 10) screen_.Hold("Return", false);
    return ticks > 20;
  });
  EXPECT_EQ(answered, GetParam());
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

// The app's own windows go on behind this system's, so another can be asked for.
TEST_F(DialogsTest, AChooserThatAnotherReplacesAnswersWithNothing) {
  const auto programs = juce::File(::testing::TempDir()).getChildFile("programs");
  ASSERT_TRUE(programs.createDirectory().wasOk());
  const auto zenity = programs.getChildFile("zenity");
  ASSERT_TRUE(zenity.replaceWithText("#!/bin/sh\n[ \"$1\" = --version ] || exec sleep 60\n", false,
                                     false, "\n"));
  ASSERT_TRUE(zenity.setExecutePermission(true));
  const std::string before = std::getenv("PATH");
  setenv("PATH", (programs.getFullPathName().toStdString() + ":" + before).c_str(), 1);
  int first = 0, second = 0;
  juce::File chosen = programs;
  dialogs.ChooseToOpen("One", programs, [&](const auto& file) {
    ++first;
    chosen = file;
  });
  EXPECT_EQ(first, 0);
  dialogs.ChooseToOpen("Another", programs, [&](const auto&) { ++second; });
  EXPECT_EQ(first, 1);
  EXPECT_EQ(chosen, juce::File());
  EXPECT_EQ(second, 0);
  setenv("PATH", before.c_str(), 1);
}

}  // namespace
}  // namespace studio
