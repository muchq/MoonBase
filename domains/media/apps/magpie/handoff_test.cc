#include "domains/media/apps/magpie/handoff.h"

#include <gtest/gtest.h>

#include <atomic>
#include <memory>
#include <thread>
#include <vector>

namespace magpie {
namespace {

TEST(HandoffTest, GivesNothingUntilThereIsSomething) {
  Handoff<int> handoff;
  EXPECT_EQ(handoff.Take(), nullptr);
}

TEST(HandoffTest, GivesTheLast) {
  Handoff<int> handoff;
  handoff.Give(std::make_shared<int>(1));
  handoff.Give(std::make_shared<int>(2));
  ASSERT_NE(handoff.Take(), nullptr);
  EXPECT_EQ(*handoff.Take(), 2);
  for (int i = 3; i < 10; ++i) {
    handoff.Give(std::make_shared<int>(i));
    EXPECT_EQ(*handoff.Take(), i);
    EXPECT_EQ(*handoff.Take(), i);
  }
}

TEST(HandoffTest, TakingNeverFrees) {
  Handoff<int> handoff;
  auto first = std::make_shared<int>(1);
  const std::weak_ptr<int> held = first;
  handoff.Give(std::move(first));
  handoff.Take();
  handoff.Give(std::make_shared<int>(2));
  handoff.Take();
  EXPECT_FALSE(held.expired());
  // That is for whoever gives the next.
  handoff.Give(std::make_shared<int>(3));
  EXPECT_TRUE(held.expired());
}

TEST(HandoffTest, LeavesNothingBehind) {
  const auto thing = std::make_shared<int>(1);
  {
    Handoff<int> handoff;
    for (int i = 0; i < 3; ++i) {
      handoff.Give(thing);
      if (i < 2) handoff.Take();
    }
    EXPECT_GT(thing.use_count(), 1);
  }
  EXPECT_EQ(thing.use_count(), 1);
}

// Or a file dropped at the wrong moment would be shown but not heard.
TEST(HandoffTest, TheLastIsTakenHoweverTheTwoMeet) {
  constexpr int kRounds = 100000;
  std::vector<std::unique_ptr<Handoff<int>>> rounds(kRounds);
  for (auto& handoff : rounds) {
    handoff = std::make_unique<Handoff<int>>();
    handoff->Give(std::make_shared<int>(1));
    handoff->Take();
    handoff->Give(std::make_shared<int>(2));
  }
  std::atomic<int> audio_at{-1}, other_at{-1};
  const auto meet = [](std::atomic<int>& mine, const std::atomic<int>& theirs, int round) {
    mine = round;
    while (theirs < round) {
    }
  };
  std::thread audio([&] {
    for (int i = 0; i < kRounds; ++i) {
      meet(audio_at, other_at, i);
      rounds[static_cast<size_t>(i)]->Take();
    }
  });
  const auto last = std::make_shared<int>(3);
  for (int i = 0; i < kRounds; ++i) {
    meet(other_at, audio_at, i);
    rounds[static_cast<size_t>(i)]->Give(last);
  }
  audio.join();
  int missed = 0;
  for (auto& handoff : rounds) missed += *handoff->Take() != 3;
  EXPECT_EQ(missed, 0);
}

// For the thread and address sanitizers to watch.
TEST(HandoffTest, BothSidesAtOnce) {
  Handoff<int> handoff;
  std::atomic<bool> done{false};
  int last = 0;
  bool ordered = true;
  std::thread audio([&] {
    for (bool finished = false; !finished;) {
      finished = done;
      if (const int* now = handoff.Take()) {
        ordered = ordered && *now >= last;
        last = *now;
      }
    }
  });
  constexpr int kGiven = 20000;
  for (int i = 1; i <= kGiven; ++i) handoff.Give(std::make_shared<int>(i));
  done = true;
  audio.join();
  EXPECT_TRUE(ordered);
  EXPECT_EQ(last, kGiven);
}

}  // namespace
}  // namespace magpie
