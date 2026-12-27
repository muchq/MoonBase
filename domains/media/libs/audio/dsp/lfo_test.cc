#include "domains/media/libs/audio/dsp/lfo.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

#include "domains/media/libs/audio/testing/signal.h"

namespace audio {
namespace {

constexpr float kRate = 48000.0f;

class LfoTest : public ::testing::Test {
 protected:
  std::vector<float> Cycles(int count) {
    std::vector<float> out(static_cast<size_t>(count * kCycle));
    for (float& sample : out) sample = lfo.Next(shape, hz, kRate, 0.02f);
    return out;
  }

  static constexpr int kCycle = 24000;
  LfoShape shape = LfoShape::kTriangle;
  float hz = 2.0f;
  Lfo lfo;
};

TEST_F(LfoTest, EachShapeSwingsFullyBothWays) {
  const auto at = [&](LfoShape wanted) {
    shape = wanted;
    lfo = {};
    const auto out = Cycles(2);
    std::vector<float> points;  // Just into each quarter of the second cycle.
    for (int quarter = 0; quarter < 4; ++quarter)
      points.push_back(out[static_cast<size_t>(kCycle + quarter * kCycle / 4 + 600)]);
    return points;
  };
  const auto expect = [](const std::vector<float>& points, const std::vector<float>& wanted) {
    for (size_t i = 0; i < 4; ++i) EXPECT_NEAR(points[i], wanted[i], 0.001f) << i;
  };
  expect(at(LfoShape::kTriangle), {0.1f, 0.9f, -0.1f, -0.9f});
  expect(at(LfoShape::kSquare), {1.0f, 1.0f, -1.0f, -1.0f});
  expect(at(LfoShape::kSawUp), {-0.95f, -0.45f, 0.05f, 0.55f});
  expect(at(LfoShape::kSawDown), {0.95f, 0.45f, -0.05f, -0.55f});
}

TEST_F(LfoTest, RandomHoldsANewLevelEachCycle) {
  shape = LfoShape::kRandom;
  const auto out = Cycles(400);
  std::vector<float> levels;
  for (size_t cycle = 0; cycle < 400; ++cycle) {
    const auto start = out.begin() + static_cast<std::ptrdiff_t>(cycle * kCycle);
    levels.push_back(start[1000]);
    ASSERT_NEAR(start[kCycle - 2], levels.back(), 1e-4f) << cycle;
    ASSERT_LE(std::abs(levels.back()), 1.0f);
    if (cycle > 0) {
      ASSERT_NE(levels[cycle], levels[cycle - 1]);
    }
  }
  // Evenly spread, with no level hinting at the next.
  std::vector<int> bins(4);
  double together = 0;
  for (size_t i = 0; i < levels.size(); ++i) {
    ++bins[static_cast<size_t>(std::clamp((levels[i] + 1) * 2, 0.0f, 3.0f))];
    if (i > 0) together += static_cast<double>(levels[i] * levels[i - 1]);
  }
  for (int count : bins) EXPECT_NEAR(count, 100, 35);
  EXPECT_NEAR(together / 400, 0.0, 0.06);
}

// So a bounce comes out the same twice.
TEST_F(LfoTest, RandomIsTheSameEachTime) {
  shape = LfoShape::kRandom;
  const auto first = Cycles(8);
  lfo = {};
  EXPECT_EQ(Cycles(8), first);
}

TEST_F(LfoTest, NoShapeJumps) {
  hz = 20.0f;
  std::vector<float> out;
  for (int round = 0; round < 40; ++round) {
    for (LfoShape next : {LfoShape::kTriangle, LfoShape::kSquare, LfoShape::kSawUp,
                          LfoShape::kSawDown, LfoShape::kRandom}) {
      shape = next;
      for (int i = 0; i < 1700; ++i) out.push_back(lfo.Next(shape, hz, kRate, 0.02f));
    }
  }
  EXPECT_LT(testing::LargestStep(out),
            0.05f);  // A fiftieth of the way, for the largest jump there is.
  EXPECT_LE(testing::Peak(out), 1.0f);
}

}  // namespace
}  // namespace audio
