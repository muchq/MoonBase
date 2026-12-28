#include "domains/media/libs/audio/dsp/stereo.h"

#include <gtest/gtest.h>

#include <cmath>

namespace audio {
namespace {

TEST(PanTest, TheMiddleIsUntouched) {
  const Frame frame = Pan(0.3f, 0.0f);
  EXPECT_EQ(frame.left, 0.3f);
  EXPECT_EQ(frame.right, 0.3f);
}

TEST(PanTest, EachEndIsOneSideOnly) {
  EXPECT_EQ(Pan(1.0f, -1.0f).right, 0.0f);
  EXPECT_EQ(Pan(1.0f, 1.0f).left, 0.0f);
  EXPECT_GT(Pan(1.0f, -0.5f).left, Pan(1.0f, -0.5f).right);
}

TEST(PanTest, ThePowerIsTheSameAnywhere) {
  for (float side = -1.0f; side <= 1.0f; side += 0.125f) {
    const Frame frame = Pan(0.5f, side);
    EXPECT_NEAR(std::hypot(frame.left, frame.right), 0.5f * std::sqrt(2.0f), 1e-6f) << side;
  }
}

TEST(PanTest, BeyondAnEndIsThatEnd) {
  EXPECT_EQ(Pan(1.0f, -1.7f).left, Pan(1.0f, -1.0f).left);
  EXPECT_EQ(Pan(1.0f, 1.7f).left, 0.0f);
}

}  // namespace
}  // namespace audio
