#include "domains/media/apps/trucks/burst.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <vector>

#include "domains/media/libs/audio/testing/signal.h"

namespace trucks {
namespace {

constexpr float kRate = 48000.0f;

std::vector<float> Play(Burst& burst, float seconds) {
  std::vector<float> out(static_cast<size_t>(seconds * kRate));
  for (float& sample : out) sample = burst.Next(kRate);
  return out;
}
std::vector<float> Play(const Contour& contour, float seconds) {
  Burst burst;
  burst.Strike(contour);
  return Play(burst, seconds);
}
float At(const std::vector<float>& played, float seconds) {
  return played[static_cast<size_t>(seconds * kRate)];
}

// As the 808's does: three falls of 10 ms, then the rest.
TEST(BurstTest, AClapIsThreeSawsAndATail) {
  const Contour clap{.decay_s = 0.1f, .curve = 0.5f, .hits = 4, .gap_s = 0.01f};
  const auto played = Play(clap, 0.2f);
  for (float start : {0.0f, 0.01f, 0.02f, 0.03f})
    EXPECT_GT(At(played, start + 0.001f), 0.75f) << start;
  for (float end : {0.00995f, 0.01995f, 0.02995f}) EXPECT_LT(At(played, end), 0.03f) << end;
  EXPECT_GT(At(played, 0.05f), 0.2f);
  EXPECT_NEAR(Length(clap), 0.13f, 0.001f);
  EXPECT_EQ(At(played, 0.14f), 0.0f);
}

TEST(BurstTest, EachBounceIsSofterAndSoonerByAsMuch) {
  const Contour drop{.decay_s = 0.02f, .hits = 5, .gap_s = 0.2f, .bounce = 0.5f};
  const auto played = Play(drop, 0.5f);
  float start = 0.0f, gap = 0.2f, strength = 1.0f;
  for (int hit = 0; hit < 5; ++hit) {
    EXPECT_NEAR(StartOf(drop, hit), start, 1e-5f) << hit;
    const auto from = static_cast<long>(start * kRate);
    const float peak = *std::max_element(played.begin() + from,
                                         played.begin() + from + static_cast<long>(gap * kRate));
    EXPECT_NEAR(peak, strength, 0.03f) << hit;
    start += gap;
    gap *= 0.5f;
    strength *= 0.5f;
  }
}

TEST(BurstTest, CurveGoesFromHeldToSteep) {
  EXPECT_GT(Fall(0.5f, -1.0f), 0.95f);
  EXPECT_FLOAT_EQ(Fall(0.5f, 0.0f), 0.5f);
  EXPECT_LT(Fall(0.5f, 1.0f), 0.05f);
  for (float curve : {-1.0f, -0.3f, 0.0f, 0.001f, 0.3f, 1.0f}) {
    EXPECT_FLOAT_EQ(Fall(0.0f, curve), 1.0f) << curve;
    EXPECT_EQ(Fall(1.0f, curve), 0.0f) << curve;
    EXPECT_EQ(Fall(7.0f, curve), 0.0f) << curve;
  }
}

TEST(BurstTest, RisesHoldsAndFalls) {
  const auto played =
      Play({.attack_s = 0.1f, .hold_s = 0.1f, .decay_s = 0.1f, .curve = 0.0f}, 0.4f);
  EXPECT_NEAR(At(played, 0.05f), 0.5f, 0.01f);
  EXPECT_NEAR(At(played, 0.15f), 1.0f, 0.001f);
  EXPECT_NEAR(At(played, 0.25f), 0.5f, 0.01f);
  EXPECT_EQ(At(played, 0.31f), 0.0f);
}

// Whatever it is doing when it is struck again.
TEST(BurstTest, NeverJumps) {
  for (const Contour& contour :
       {Contour{}, Contour{.decay_s = 0.005f, .curve = 0.0f, .hits = 9, .gap_s = 0.02f},
        Contour{.hold_s = 0.5f, .decay_s = 0.01f, .curve = -1.0f},
        Contour{.attack_s = 0.05f, .hits = 17, .gap_s = 0.03f, .bounce = 0.7f}}) {
    for (float again : {0.0001f, 0.003f, 0.011f, 0.0205f, 0.1f}) {
      Burst burst;
      burst.Strike(contour);
      auto played = Play(burst, again);
      burst.Strike(contour);
      const auto rest = Play(burst, 0.3f);
      played.insert(played.end(), rest.begin(), rest.end());
      EXPECT_GT(audio::testing::Peak(played), 0.5f) << again;
      EXPECT_LT(audio::testing::LargestStep(played), 0.06f) << again;
    }
  }
}

TEST(BurstTest, AnotherStrikeIsAsHardAsTheFirst) {
  Burst burst;
  burst.Strike({.hits = 3, .gap_s = 0.05f, .bounce = 0.3f});
  Play(burst, 0.12f);
  EXPECT_LT(burst.strength(), 0.2f);
  burst.Strike({.hits = 3, .gap_s = 0.05f, .bounce = 0.3f});
  EXPECT_GT(audio::testing::Peak(Play(burst, 0.01f)), 0.95f);
  EXPECT_EQ(burst.strength(), 1.0f);
}

TEST(BurstTest, IsOverWhenItsLengthSaysSo) {
  for (const Contour& contour : {Contour{}, Contour{.hits = 6, .gap_s = 0.07f, .bounce = 0.8f},
                                 Contour{.attack_s = 0.2f, .hold_s = 0.05f}}) {
    Burst burst;
    EXPECT_TRUE(burst.idle());
    burst.Strike(contour);
    Play(burst, Length(contour) - 0.001f);
    EXPECT_FALSE(burst.idle());
    Play(burst, 0.002f);
    EXPECT_TRUE(burst.idle());
    EXPECT_EQ(burst.Next(kRate), 0.0f);
  }
}

TEST(BurstTest, IsDrawnAsItSounds) {
  const Contour contour{
      .attack_s = 0.01f, .decay_s = 0.1f, .curve = 0.4f, .hits = 4, .gap_s = 0.06f, .bounce = 0.7f};
  const auto played = Play(contour, 0.4f);
  EXPECT_GT(audio::testing::Peak(played), 0.95f);
  for (size_t i = 0; i < played.size(); i += 7)
    ASSERT_NEAR(LevelAt(contour, static_cast<float>(i) / kRate), played[i], 0.02f) << i;
}

}  // namespace
}  // namespace trucks
