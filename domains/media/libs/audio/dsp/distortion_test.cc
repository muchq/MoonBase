#include "domains/media/libs/audio/dsp/distortion.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

#include "domains/media/libs/audio/testing/signal.h"

namespace audio {
namespace {

using testing::Peak;
using testing::Tone;

constexpr float kRate = 48000.0f;

class DistortionTest : public ::testing::Test {
 protected:
  // Half a second of a sine, once it has settled.
  std::vector<float> Render(float hz, float size = 1.0f) {
    Distortion distortion;
    std::vector<float> out;
    for (int i = 0; i < 28800; ++i) {
      const double turn = static_cast<double>(hz) * i / static_cast<double>(kRate);
      const float in = size * static_cast<float>(std::sin(2.0 * std::numbers::pi * turn));
      const float sample = distortion.Process(in, settings, kRate);
      if (i >= 4800) out.push_back(sample);
    }
    return out;
  }
  DistortionSettings settings{.amount = 0.6f};
};

TEST_F(DistortionTest, NoneOfItLeavesTheSoundAlone) {
  settings = {.amount = 0.0f, .tone_hz = 200.0f};
  Distortion distortion;
  for (float in : {0.3f, -0.9f, 1.4f, 0.0f, 0.02f})
    EXPECT_EQ(distortion.Process(in, settings, kRate), in);
}

TEST_F(DistortionTest, MoreOfItMakesMoreHarmonics) {
  const auto fifth = [&](float amount) {
    settings.amount = amount;
    const auto out = Render(200.0f);
    return Tone(out, 1000.0f, kRate) / Tone(out, 200.0f, kRate);
  };
  EXPECT_EQ(std::round(1000.0f * fifth(0.0f)), 0.0f);
  EXPECT_GT(fifth(0.3f), 0.003f);
  EXPECT_GT(fifth(0.7f), 5.0f * fifth(0.3f));
}

TEST_F(DistortionTest, ToneTakesTheTopOff) {
  settings.amount = 1.0f;
  const auto high = [&](float tone) {
    settings.tone_hz = tone;
    return Tone(Render(200.0f), 5000.0f, kRate);
  };
  EXPECT_LT(high(1500.0f), 0.1f * high(20000.0f));
}

TEST_F(DistortionTest, ItIsNeverMuchLouderOrQuieterThanItCame) {
  for (float amount : {0.1f, 0.4f, 0.7f, 1.0f}) {
    settings.amount = amount;
    for (float hz : {60.0f, 200.0f, 1000.0f}) {
      const float peak = Peak(Render(hz));
      EXPECT_GT(peak, 0.4f) << amount << " " << hz;
      EXPECT_LT(peak, 1.3f) << amount << " " << hz;
    }
  }
}

// It folds back between the harmonics, where nothing else is.
TEST_F(DistortionTest, LittleFoldsBack) {
  constexpr float kHz = 1234.0f;
  const auto out = Render(kHz);
  float folded = 0.0f;
  for (int harmonic = 21; harmonic < 40; harmonic += 2) {
    const float back = std::abs(kRate - kHz * static_cast<float>(harmonic));
    folded = std::max(folded, Tone(out, back, kRate));
  }
  EXPECT_LT(folded, 0.02f * Tone(out, kHz, kRate));
}

// More does of a high note at full tilt. Twice the rate would halve it, for twice the work.
TEST_F(DistortionTest, AHighNoteAtFullTiltFoldsSomeBack) {
  constexpr float kHz = 3700.0f;
  settings = {.amount = 1.0f};
  const auto out = Render(kHz);
  float folded = 0.0f;
  for (int harmonic = 7; harmonic < 20; harmonic += 2) {
    const float back = std::abs(kRate - kHz * static_cast<float>(harmonic));
    if (back < kRate / 2.0f) folded = std::max(folded, Tone(out, back, kRate));
  }
  EXPECT_LT(folded, 0.05f * Tone(out, kHz, kRate));
}

TEST_F(DistortionTest, AQuietSoundStartsWithoutAClick) {
  EXPECT_NEAR(Saturator().Next(0.01f), 0.005f, 1e-5f);
  EXPECT_EQ(Saturator().Next(0.0f), 0.0f);
}

TEST_F(DistortionTest, TurningItUpFromNothingDoesNotClick) {
  Distortion distortion;
  std::vector<float> out;
  for (int i = 0; i < 9600; ++i) {
    settings = {.amount = static_cast<float>(i) / 9600.0f * 0.5f, .tone_hz = 1000.0f};
    const float turn = 100.0f * static_cast<float>(i) / kRate;
    out.push_back(distortion.Process(0.5f * std::sin(2.0f * std::numbers::pi_v<float> * turn),
                                     settings, kRate));
  }
  EXPECT_LT(testing::LargestStep(out), 0.12f);
}

}  // namespace
}  // namespace audio
