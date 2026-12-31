#include "domains/media/libs/engine/delay.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace engine {
namespace {

constexpr int kMost = 100, kFade = 50;

class DelayTest : public ::testing::Test {
 protected:
  // Plays on, a rising line on the left and a falling one on the right, in place.
  std::vector<float> Play(int samples, int wanted, bool at_once = false) {
    std::vector<float> left, right;
    for (int i = 0; i < samples; ++i, ++at) {
      left.push_back(static_cast<float>(at));
      right.push_back(static_cast<float>(-at));
    }
    const std::array both{left.data(), right.data()};
    // The same from one place to another.
    std::vector<float> to(left.size()), to_right(left.size());
    const std::array out{to.data(), to_right.data()};
    apart.Play(both.data(), out.data(), samples, wanted, at_once);
    delay.Play(both.data(), both.data(), samples, wanted, at_once);
    EXPECT_EQ(to, left);
    for (size_t i = 0; i < left.size(); ++i) EXPECT_EQ(left[i], -right[i]);
    return left;
  }

  Delay delay{kMost, kFade}, apart{kMost, kFade};
  int at = 1;
};

TEST_F(DelayTest, IsNoneAtFirst) {
  EXPECT_EQ(Play(3, 0), (std::vector{1.0f, 2.0f, 3.0f}));
  EXPECT_TRUE(delay.Is(0));
}

TEST_F(DelayTest, AtOnceItIsSilentUntilTheSoundComes) {
  EXPECT_EQ(Play(5, 2, true), (std::vector{0.0f, 0.0f, 1.0f, 2.0f, 3.0f}));
  EXPECT_TRUE(delay.Is(2));
  EXPECT_EQ(Play(2, 2), (std::vector{4.0f, 5.0f}));
}

TEST_F(DelayTest, GetsThereAndBackWithoutAJump) {
  Play(10, 0);
  auto all = Play(400, 80);
  EXPECT_TRUE(delay.Is(80));
  EXPECT_EQ(all.back(), static_cast<float>(at - 1 - 80));
  for (const int wanted : {20, 100, 0}) {
    const auto more = Play(400, wanted);
    all.insert(all.end(), more.begin(), more.end());
    EXPECT_TRUE(delay.Is(wanted));
    EXPECT_EQ(all.back(), static_cast<float>(at - 1 - wanted));
  }
  // By 1 for the line itself, and by all of the way over the fade.
  for (size_t i = 1; i < all.size(); ++i)
    ASSERT_LE(std::abs(all[i] - all[i - 1]), 1.0f + 100.0f / kFade + 0.01f) << i;
}

// It keeps no more than it has to, and goes round that in steps of any size.
TEST_F(DelayTest, IsExactWhateverTheBlock) {
  for (const int wanted : {1, 33, 64, 99, 100}) {
    at = 1;
    Play(200, wanted, true);
    for (const int samples : {1, 7, 64, 99, 100, 127, 128, 129, 500})
      for (int turn = 0; turn < 3; ++turn) {
        const int first = at;
        const auto all = Play(samples, wanted);
        for (int i = 0; i < samples; ++i)
          ASSERT_EQ(all[static_cast<size_t>(i)], static_cast<float>(first + i - wanted))
              << wanted << " late, " << samples << " at once";
      }
  }
}

TEST_F(DelayTest, IsNeverMoreThanItHasRoomFor) {
  EXPECT_EQ(Play(300, 1000, true).back(), 300.0f - kMost);
  EXPECT_TRUE(delay.Is(1000));
}

// As it may be of another track next.
TEST_F(DelayTest, ForgetsWhatItHeardOnceItIsAtRest) {
  Delay line(1000, 10);
  std::array<std::vector<float>, 2> audio;
  const auto play = [&](float level, int samples, int wanted) {
    for (auto& side : audio) side.assign(static_cast<size_t>(samples), level);
    const std::array both{audio[0].data(), audio[1].data()};
    line.Play(both.data(), both.data(), samples, wanted, false);
  };
  play(1.0f, 500, 100);
  play(1.0f, 500, 0);
  ASSERT_TRUE(line.Is(0));
  play(0.25f, 500, 100);
  EXPECT_EQ(*std::ranges::max_element(audio[0]), 0.25f);
  EXPECT_TRUE(line.Is(100));
}

}  // namespace
}  // namespace engine
