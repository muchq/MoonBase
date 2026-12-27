#include "domains/media/libs/audio/dsp/smoothing.h"

#include <gtest/gtest.h>

namespace audio {
namespace {

TEST(SmoothingTest, ArrivesInTheTimeAskedAtAnySampleRate) {
  for (float rate : {8000.0f, 48000.0f, 192000.0f}) {
    const float coefficient = Approach(0.1f, 0.01f, rate);
    Smoothed value;
    value.Snap(1.0f);
    float now = 1.0f;
    for (int i = 0; i < static_cast<int>(rate / 20); ++i) now = value.Next(3.0f, coefficient);
    EXPECT_NEAR(now, 2.8f, 0.005f) << rate;  // Half the time leaves a tenth.
    for (int i = 0; i < static_cast<int>(rate / 20); ++i) now = value.Next(3.0f, coefficient);
    EXPECT_NEAR(now, 2.98f, 0.005f) << rate;
  }
}

TEST(SmoothingTest, LessThanASampleIsAJump) {
  for (float samples : {0.0f, 0.9f}) {
    Smoothed value;
    EXPECT_EQ(value.Next(3.0f, Approach(samples / 48000.0f, 0.01f, 48000.0f)), 3.0f);
  }
}

}  // namespace
}  // namespace audio
