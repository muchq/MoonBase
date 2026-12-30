#include "domains/media/apps/magpie/recording.h"

#include <gtest/gtest.h>

#include <cmath>
#include <limits>
#include <numbers>
#include <vector>

#include "domains/media/libs/audio/testing/signal.h"

namespace magpie {
namespace {

using audio::testing::Peak;
using audio::testing::Tone;

constexpr float kRate = 48000.0f;

std::vector<float> Sine(float hz, float level = 0.5f, size_t size = 96000) {
  std::vector<float> out(size);
  for (size_t i = 0; i < size; ++i) {
    const double turns = std::fmod(static_cast<double>(hz) * static_cast<double>(i) / kRate, 1.0);
    out[i] = level * static_cast<float>(std::sin(2.0 * std::numbers::pi * turns));
  }
  return out;
}

// A stretch from the middle, away from the edges.
std::vector<float> Play(const Recording& recording, double step, size_t samples = 8192) {
  std::vector<float> out(samples);
  double position = 1000.3;
  for (float& sample : out) {
    sample = recording.At(position, step).left;
    position += step;
  }
  return out;
}

TEST(RecordingTest, AtItsOwnSpeedItIsWhatWasRecorded) {
  const Samples samples{.left = Sine(9000.0f), .right = Sine(500.0f)};
  const Recording recording(samples);
  for (size_t i = 0; i < 2000; ++i) {
    const audio::Frame frame = recording.At(static_cast<double>(i), 1.0);
    ASSERT_NEAR(frame.left, samples.left[i], 1e-6f) << i;
    ASSERT_NEAR(frame.right, samples.right[i], 1e-6f) << i;
  }
}

TEST(RecordingTest, MonoIsTheSameOnBothSides) {
  const Recording recording({.left = Sine(500.0f)});
  const audio::Frame frame = recording.At(30.5, 1.3);
  EXPECT_NE(frame.left, 0.0f);
  EXPECT_EQ(frame.left, frame.right);
}

TEST(RecordingTest, AToneKeepsItsLevelAtAnySpeed) {
  const Recording recording({.left = Sine(300.0f)});
  for (double step : {0.1, 0.5, 0.97, 1.0, 1.5, 2.0, 2.1, 5.7, 9.0})
    EXPECT_NEAR(Tone(Play(recording, step), static_cast<float>(300.0 * step), kRate), 0.5f, 0.005f)
        << step;
}

// All but the tone itself is something the reading made up.
TEST(RecordingTest, BetweenSamplesItIsClean) {
  const Recording recording({.left = Sine(5000.0f)});
  std::vector<float> out = Play(recording, 0.37);
  const std::vector<float> low = Sine(static_cast<float>(5000.0 * 0.37), 0.5f, out.size());
  double error = 0.0, sine = 0.0, cosine = 0.0;
  // Takes away the best fit of the tone.
  const double turn = 2.0 * std::numbers::pi * 5000.0 * 0.37 / kRate;
  for (size_t i = 0; i < out.size(); ++i) {
    sine += out[i] * std::sin(turn * static_cast<double>(i));
    cosine += out[i] * std::cos(turn * static_cast<double>(i));
  }
  const double scale = 2.0 / static_cast<double>(out.size());
  for (size_t i = 0; i < out.size(); ++i) {
    const double t = turn * static_cast<double>(i);
    error = std::max(error, std::abs(out[i] - scale * (sine * std::sin(t) + cosine * std::cos(t))));
  }
  EXPECT_LT(error, 0.5e-3);  // 60 dB down.
}

TEST(RecordingTest, WhatIsTooHighToPlayThatFastIsLeftOut) {
  for (const auto& [hz, step] : {std::pair{15000.0f, 2.0},
                                 {20000.0f, 1.9},
                                 {9000.0f, 5.0},
                                 {3000.0f, 16.0},
                                 {21000.0f, 3.0}}) {
    const Recording recording({.left = Sine(hz)});
    EXPECT_LT(Peak(Play(recording, step, 4000)), 0.005f) << hz << " x " << step;
  }
}

TEST(RecordingTest, SlidingThroughSpeedsHasNoSteps) {
  const Recording recording({.left = Sine(100.0f)});
  double position = 100.0;
  float last = recording.At(position, 1.0).left, most = 0.0f;
  for (double step = 1.0; step < 4.2; step += 0.0005) {
    position += step;
    const float now = recording.At(position, step).left;
    // As steep as the tone is there, and a little.
    const float steepest = 0.5f * 2.0f * std::numbers::pi_v<float> * 100.0f / kRate;
    most = std::max(most, std::abs(now - last) / (steepest * static_cast<float>(step)));
    last = now;
  }
  EXPECT_LT(most, 1.02f);
}

TEST(RecordingTest, AroundItIsSilence) {
  const Recording recording({.left = std::vector<float>(500, 0.5f)});
  for (double position : {-1e12, -100.0, 600.0, 1e12, std::numeric_limits<double>::quiet_NaN()})
    for (double step : {0.5, 1.0, 40.0}) {
      if (step == 40.0 && std::abs(position) < 1e9) continue;  // Smears further.
      EXPECT_EQ(recording.At(position, step).left, 0.0f) << position << " x " << step;
    }
}

TEST(RecordingTest, NothingAndNextToNothingCanBePlayed) {
  for (size_t size : {0u, 1u, 2u, 65u}) {
    const Recording recording({.left = std::vector<float>(size, 0.5f)});
    EXPECT_EQ(recording.size(), size);
    for (double position = -40.0; position < 100.0; position += 0.7)
      for (double step : {0.01, 1.0, 3.0, 1000.0})
        EXPECT_LE(std::abs(recording.At(position, step).left), 0.7f);
  }
}

TEST(RecordingTest, WhatIsNoNumberIsSilence) {
  std::vector<float> left(1000, 0.25f);
  left[500] = std::numeric_limits<float>::infinity();
  left[501] = std::numeric_limits<float>::quiet_NaN();
  const Recording recording({.left = left, .right = left});
  EXPECT_EQ(recording.samples().left[500], 0.0f);
  EXPECT_EQ(recording.samples().right[501], 0.0f);
  for (double position = 400.0; position < 600.0; position += 0.3)
    ASSERT_LT(std::abs(recording.At(position, 3.0).left), 1.0f);
}

// Such as one turn of a wave, to loop.
TEST(RecordingTest, NorDoesATinyOneAlias) {
  for (size_t size : {40u, 64u, 100u, 200u}) {
    Samples samples{.left = std::vector<float>(size)};
    for (size_t i = 0; i < size; ++i)
      samples.left[i] = std::sin(2.0f * std::numbers::pi_v<float> * 0.2f * static_cast<float>(i));
    const Recording recording(std::move(samples));
    for (double step : {8.0, 16.0}) {
      const auto middle = static_cast<double>(size) / 2.0;
      for (double at = middle - 8.0; at < middle + 8.0; at += 1.0)
        EXPECT_LT(std::abs(recording.At(at, step).left), 0.15f) << size << " " << step;
    }
  }
}

TEST(RecordingTest, AtFullLevelItsLoudestSampleIsFullScale) {
  Samples quiet{.left = {0.0f, 0.1f, -0.05f}, .right = {0.0f, -0.2f, 0.1f}};
  quiet = AtFullLevel(std::move(quiet));
  EXPECT_NEAR(quiet.right[1], -1.0f, 1e-6f);
  EXPECT_NEAR(quiet.left[1], 0.5f, 1e-6f);  // The sides stay as they were to each other.
  EXPECT_NEAR(AtFullLevel({.left = {8.0f, 4.0f}}).left[1], 0.5f, 1e-6f);
  EXPECT_EQ(AtFullLevel({.left = {0.0f, 0.0f}}).left[1], 0.0f);
  // Nothing but noise stays quiet.
  EXPECT_NEAR(AtFullLevel({.left = {1e-5f}}).left[0], 1e-3f, 1e-6f);
  // One bad sample doesn't hide the rest.
  constexpr float kInfinity = std::numeric_limits<float>::infinity();
  EXPECT_NEAR(AtFullLevel({.left = {0.5f, kInfinity}}).left[0], 1.0f, 1e-6f);
}

TEST(RecordingTest, TheShinyThingIsAMiddleCThatDiesAway) {
  const Samples shiny = Shiny();
  EXPECT_LE(Peak(shiny.left), 1.0f);
  EXPECT_GT(Peak(shiny.left), 0.5f);
  EXPECT_GT(Tone({shiny.left.begin(), shiny.left.begin() + 24000}, 261.6256f, shiny.rate), 0.1f);
  EXPECT_LT(Peak({shiny.left.end() - 480, shiny.left.end()}), 1e-3f);
  EXPECT_LT(std::abs(shiny.left.front()), 1e-3f);
}

}  // namespace
}  // namespace magpie
