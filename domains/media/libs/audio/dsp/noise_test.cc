#include "domains/media/libs/audio/dsp/noise.h"

#include <gtest/gtest.h>

#include <cmath>
#include <numbers>
#include <numeric>
#include <vector>

namespace audio {
namespace {

constexpr float kRate = 48000.0f;

std::vector<float> Hiss(std::uint32_t seed, float seconds, float sample_rate = kRate) {
  Random random(seed);
  std::vector<float> noise(static_cast<size_t>(seconds * sample_rate));
  for (float& sample : noise) sample = WhiteGain(sample_rate) * random.Signed();
  return noise;
}

float Dot(const std::vector<float>& a, const std::vector<float>& b) {
  return std::inner_product(a.begin(), a.end(), b.begin(), 0.0f) / static_cast<float>(a.size());
}
float Rms(const std::vector<float>& a) { return std::sqrt(Dot(a, a)); }

TEST(NoiseTest, IsAsLoudAsASaw) {
  EXPECT_NEAR(Rms(Hiss(1, 2.0f)), 1.0f / std::numbers::sqrt3_v<float>, 0.01f);
}

// No sample says anything about a later one, so no pitch stands out.
TEST(NoiseTest, IsWhite) {
  const auto noise = Hiss(1, 2.0f);
  const float all = Dot(noise, noise);
  for (size_t later : {1u, 2u, 3u, 10u, 100u, 1000u}) {
    const std::vector<float> now(noise.begin(), noise.end() - static_cast<std::ptrdiff_t>(later));
    const std::vector<float> then(noise.begin() + static_cast<std::ptrdiff_t>(later), noise.end());
    EXPECT_NEAR(Dot(now, then) / all, 0.0f, 0.02f) << later;
  }
}

TEST(NoiseTest, WhatAFilterLeavesIsAsLoudAtAnySampleRate) {
  const auto under_2k = [](float sample_rate) {
    auto noise = Hiss(1, 4.0f, sample_rate);
    float low = 0.0f;
    for (float& sample : noise)
      sample = low += (1.0f - std::exp(-12566.0f / sample_rate)) * (sample - low);
    return Rms(noise);
  };
  const float usual = under_2k(kRate);
  ASSERT_GT(usual, 0.05f);
  for (float sample_rate : {44100.0f, 96000.0f, 192000.0f})
    EXPECT_NEAR(20.0f * std::log10(under_2k(sample_rate) / usual), 0.0f, 0.5f) << sample_rate;
}

// A synth seeds it by the key, and the keys of a chord are next to each other.
TEST(NoiseTest, ASeedAlwaysGivesTheSameAndTheNextHasNothingInCommonWithIt) {
  const auto noise = Hiss(60, 2.0f), next = Hiss(61, 2.0f);
  ASSERT_GT(Rms(noise), 0.1f);
  EXPECT_EQ(noise, Hiss(60, 2.0f));
  EXPECT_NEAR(Dot(noise, next) / Dot(noise, noise), 0.0f, 0.02f);
}

}  // namespace
}  // namespace audio
