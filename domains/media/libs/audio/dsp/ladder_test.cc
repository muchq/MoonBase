#include "domains/media/libs/audio/dsp/ladder.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

#include "domains/media/libs/audio/testing/signal.h"

namespace audio {
namespace {

using testing::LargestStep;
using testing::Peak;
using testing::Tone;

constexpr float kRate = 48000.0f;
constexpr float kSmoothing = 0.005f;
constexpr float kQuiet = 0.001f;  // Too quiet to saturate anything.
constexpr FilterType kTypes[] = {FilterType::kLowPass, FilterType::kHighPass,
                                 FilterType::kBandPass};
constexpr FilterSlope kSlopes[] = {FilterSlope::k12, FilterSlope::k24};

std::vector<float> Sine(float hz, float level, int samples = 24000) {
  std::vector<float> out;
  for (int i = 0; i < samples; ++i)
    out.push_back(level * static_cast<float>(std::sin(2 * std::numbers::pi * hz * i / kRate)));
  return out;
}

std::vector<float> Through(Ladder& ladder, std::vector<float> sound,
                           const LadderSettings& settings) {
  for (float& sample : sound) sample = ladder.Process(sample, settings, kRate, kSmoothing);
  return sound;
}

// How much louder a sine comes out, once it has settled.
float Gain(float hz, float level, const LadderSettings& settings, float at = 1.0f) {
  Ladder ladder;
  auto out = Through(ladder, Sine(hz, level), settings);
  out.erase(out.begin(), out.begin() + 12000);
  return Tone(out, at * hz, kRate) / level;
}

// Editors draw Magnitude, so it has to be what the filter does.
TEST(LadderTest, MagnitudeIsWhatItDoesToAQuietSound) {
  for (FilterType type : kTypes)
    for (FilterSlope slope : kSlopes)
      for (float resonance : {0.0f, 0.4f, 0.8f})
        for (float hz : {250.0f, 1000.0f, 2000.0f, 5000.0f}) {
          const LadderSettings settings{type, slope, 1000.0f, resonance};
          const float expected = Ladder::Magnitude(hz, settings);
          EXPECT_NEAR(Gain(hz, kQuiet, settings), expected, 0.06f * expected + 2e-3f)
              << hz << " Hz, type " << static_cast<int>(type) << ", slope "
              << static_cast<int>(slope) << ", resonance " << resonance;
        }
}

TEST(LadderTest, FallsAtItsSlope) {
  const auto falls = [](FilterType type, FilterSlope slope, float from, float to) {
    const LadderSettings settings{type, slope, 1000.0f, 0.2f};
    return 20.0f * std::log10(Ladder::Magnitude(from, settings) / Ladder::Magnitude(to, settings));
  };
  for (const auto& [slope, db] : {std::pair{FilterSlope::k12, 12.0f}, {FilterSlope::k24, 24.0f}}) {
    EXPECT_NEAR(falls(FilterType::kLowPass, slope, 16000.0f, 32000.0f), db, 0.5f);
    EXPECT_NEAR(falls(FilterType::kHighPass, slope, 60.0f, 30.0f), db, 0.5f);
    EXPECT_NEAR(falls(FilterType::kBandPass, slope, 16000.0f, 32000.0f), db / 2.0f, 0.5f);
    EXPECT_NEAR(falls(FilterType::kBandPass, slope, 60.0f, 30.0f), db / 2.0f, 0.5f);
  }
}

TEST(LadderTest, PassesWhatItShouldAboutAsLoud) {
  EXPECT_NEAR(Ladder::Magnitude(50.0f, {.type = FilterType::kLowPass}), 1.0f, 0.05f);
  EXPECT_NEAR(Ladder::Magnitude(20000.0f, {.type = FilterType::kHighPass}), 1.0f, 0.05f);
  for (FilterSlope slope : kSlopes)
    EXPECT_NEAR(Ladder::Magnitude(1000.0f, {FilterType::kBandPass, slope}), 1.0f, 0.05f);
  // And however hard it is resonating, some of the lows are left.
  EXPECT_GT(Ladder::Magnitude(50.0f, {.resonance = 1.0f}), 0.5f);
}

TEST(LadderTest, AtFullResonanceItSingsInTune) {
  for (float hz : {110.0f, 1000.0f, 5000.0f}) {
    Ladder ladder;
    const LadderSettings settings{.cutoff_hz = hz, .resonance = 1.0f};
    std::vector<float> knock(96000);
    knock[0] = 0.5f;
    auto out = Through(ladder, knock, settings);
    out.erase(out.begin(), out.begin() + 72000);
    EXPECT_GT(Peak(out), 0.1f) << hz;  // Still, after a second and a half.
    EXPECT_LT(Peak(out), 2.0f) << hz;
    int crossings = 0;
    for (size_t i = 1; i < out.size(); ++i) crossings += out[i - 1] < 0.0f && out[i] >= 0.0f;
    EXPECT_NEAR(12.0f * std::log2(static_cast<float>(crossings) * 2.0f / hz), 0.0f, 0.35f) << hz;
  }
}

TEST(LadderTest, ALoudSoundSquashesTheResonance) {
  const LadderSettings settings{.resonance = 0.9f};
  EXPECT_LT(Gain(1000.0f, 1.0f, settings), 0.5f * Gain(1000.0f, kQuiet, settings));
}

TEST(LadderTest, DriveThickensMoreThanItLoudens) {
  LadderSettings settings{.cutoff_hz = 8000.0f};
  const float clean = Gain(200.0f, 0.5f, settings);
  EXPECT_LT(Gain(200.0f, 0.5f, settings, 3.0f), 0.03f * clean);
  settings.drive_db = 24.0f;
  const float driven = Gain(200.0f, 0.5f, settings);
  EXPECT_GT(Gain(200.0f, 0.5f, settings, 3.0f), 0.15f * driven);
  EXPECT_NEAR(20.0f * std::log10(driven / clean), 0.0f, 6.0f);
}

// What a drive adds past the top of the range folds back, where nothing hides it.
TEST(LadderTest, DrivingAHighNoteHardlyAliases) {
  constexpr float kHz = 3010.0f;
  const LadderSettings settings{.cutoff_hz = 16000.0f, .drive_db = 12.0f};
  Ladder ladder;
  auto out = Through(ladder, Sine(kHz, 0.5f, 48000), settings);
  out.erase(out.begin(), out.begin() + 24000);
  float folded = 0.0f;
  for (int harmonic = 17; harmonic <= 63; harmonic += 2) {
    const float back = std::abs(std::remainder(static_cast<float>(harmonic) * kHz, kRate));
    if (back < 16000.0f) folded = std::max(folded, Tone(out, back, kRate));
  }
  EXPECT_LT(20.0f * std::log10(folded / Tone(out, kHz, kRate)), -50.0f);
}

TEST(LadderTest, MovingItDoesNotClick) {
  const auto sound = Sine(110.0f, 0.5f);
  for (FilterType type : kTypes)
    for (FilterSlope slope : kSlopes) {
      Ladder ladder;
      auto before = Through(ladder, sound, {.cutoff_hz = 800.0f, .resonance = 0.3f});
      const auto after = Through(ladder, sound, {type, slope, 800.0f, 0.3f});
      const float step = LargestStep(before);
      before.insert(before.end(), after.begin(), after.end());
      EXPECT_LT(LargestStep(before), 1.6f * step)
          << static_cast<int>(type) << " " << static_cast<int>(slope);
    }
}

TEST(LadderTest, StaysBoundedAtTheExtremes) {
  for (float rate : {8000.0f, 44100.0f, 192000.0f})
    for (FilterType type : kTypes)
      for (float hz : {1.0f, 20000.0f})
        for (float drive : {0.0f, 40.0f}) {
          Ladder ladder;
          for (int i = 0; i < 20000; ++i) {
            const float in = i / 50 % 2 == 0 ? 4.0f : -4.0f;
            const float out =
                ladder.Process(in, {type, FilterSlope::k24, hz, 1.0f, drive}, rate, kSmoothing);
            ASSERT_LT(std::abs(out), 40.0f) << rate << " " << hz << " " << drive << " " << i;
          }
        }
}

TEST(LadderTest, ResetForgetsEverything) {
  const auto sound = Sine(300.0f, 0.8f, 2000);
  Ladder fresh, used;
  Through(used, sound, {.type = FilterType::kHighPass, .resonance = 1.0f});
  used.Reset();
  EXPECT_EQ(Through(used, sound, {}), Through(fresh, sound, {}));
}

}  // namespace
}  // namespace audio
