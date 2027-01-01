#include "domains/media/apps/multienvelope/chaos.h"

#include <gtest/gtest.h>

#include <cmath>
#include <limits>
#include <vector>

namespace multienvelope {
namespace {

std::vector<float> Swing(Chaos& chaos, float turns, int samples) {
  std::vector<float> out;
  for (int i = 0; i < samples; ++i) out.push_back(chaos.Next(turns));
  return out;
}

int Turnings(const std::vector<float>& out) {
  int count = 0;
  for (size_t i = 1; i + 1 < out.size(); ++i)
    count += (out[i] - out[i - 1]) * (out[i + 1] - out[i]) < 0.0f;
  return count;
}

TEST(ChaosTest, StaysInRangeAndUsesMostOfIt) {
  Chaos chaos;
  float low = 0.0f, high = 0.0f;
  for (const float sample : Swing(chaos, 0.001f, 1'000'000)) {
    ASSERT_GE(sample, -1.0f);
    ASSERT_LE(sample, 1.0f);
    low = std::min(low, sample);
    high = std::max(high, sample);
  }
  EXPECT_LT(low, -0.8f);
  EXPECT_GT(high, 0.8f);
}

TEST(ChaosTest, IsTheSameEveryTimeFromItsStart) {
  Chaos first, second;
  const auto expected = Swing(first, 0.001f, 50'000);
  EXPECT_EQ(Swing(second, 0.001f, 50'000), expected);
  EXPECT_NE(Swing(first, 0.001f, 50'000), expected) << "It never comes back";
  first.Reset();
  EXPECT_EQ(Swing(first, 0.001f, 50'000), expected);
}

TEST(ChaosTest, EachGoesItsOwnWay) {
  Chaos first(0), second(1);
  const auto a = Swing(first, 0.001f, 50'000), b = Swing(second, 0.001f, 50'000);
  float apart = 0.0f;
  for (size_t i = 0; i < a.size(); ++i) apart = std::max(apart, std::abs(a[i] - b[i]));
  EXPECT_GT(apart, 0.5f);
}

TEST(ChaosTest, GoesRoundAboutAsOftenAsItIsTold) {
  Chaos chaos;
  // It turns twice each time round.
  const int turnings = Turnings(Swing(chaos, 0.001f, 1'000'000));
  EXPECT_GT(turnings, 1600);
  EXPECT_LT(turnings, 2400);
}

// For as long as two that start together stay together, which is not for long.
TEST(ChaosTest, MovesAsFarInOneLongStepAsInManyShort) {
  Chaos slow, fast;
  const auto fine = Swing(slow, 0.0005f, 20'000);
  const auto coarse = Swing(fast, 0.005f, 2000);
  for (size_t i = 0; i < coarse.size(); ++i) ASSERT_NEAR(coarse[i], fine[10 * i + 9], 1e-3f) << i;
  EXPECT_GT(std::abs(coarse.back() - coarse.front()), 0.2f);  // Or the rest shows nothing.
}

TEST(ChaosTest, AnyStepLeavesItInRange) {
  Chaos chaos;
  constexpr float kInfinity = std::numeric_limits<float>::infinity();
  for (const float turns : {0.0f, 0.5f, 1.0f, 50.0f, -3.0f, kInfinity})
    for (const float sample : Swing(chaos, turns, 2000)) {
      ASSERT_TRUE(std::isfinite(sample)) << turns;
      ASSERT_LE(std::abs(sample), 1.0f) << turns;
    }
}

TEST(ChaosTest, StandsStillForNoStep) {
  Chaos chaos;
  Swing(chaos, 0.001f, 1000);
  const float here = chaos.Next(0.0f);
  EXPECT_EQ(chaos.Next(0.0f), here);
}

}  // namespace
}  // namespace multienvelope
