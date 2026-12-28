#include "domains/media/libs/audio/dsp/filter.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

#include "domains/media/libs/audio/dsp/smoothing.h"
#include "domains/media/libs/audio/testing/signal.h"

namespace audio {
namespace {

constexpr float kRate = 48000.0f;
constexpr float kCutoff = 1000.0f;
constexpr FilterType kTypes[] = {FilterType::kLowPass, FilterType::kHighPass, FilterType::kBandPass,
                                 FilterType::kNotch};
constexpr FilterSlope kSlopes[] = {FilterSlope::k12, FilterSlope::k24, FilterSlope::k48};
constexpr float kDbPerOctave[] = {12.0f, 24.0f, 48.0f};

float Sine(float hz, int i) {
  return static_cast<float>(std::sin(2 * std::numbers::pi * hz * i / kRate));
}

float Db(float hz, const FilterSettings& settings) {
  return 20.0f * std::log10(Filter::Magnitude(hz, settings));
}

// Editors draw Magnitude, so it has to be what the filter does.
TEST(FilterTest, MagnitudeIsWhatTheFilterDoes) {
  for (FilterType type : kTypes) {
    for (FilterSlope slope : kSlopes) {
      for (float resonance : {0.0f, 0.5f, 1.0f}) {
        for (float hz : {250.0f, 1000.0f, 2000.0f}) {
          const FilterSettings settings{type, slope, kCutoff, resonance};
          Filter filter;
          std::vector<float> out;
          for (int i = 0; i < 48000; ++i) {
            const float sample = filter.Process(Sine(hz, i), settings, kRate, 0.005f);
            if (i >= 24000) out.push_back(sample);
          }
          const float expected = Filter::Magnitude(hz, settings);
          // The bilinear transform squeezes the top a little, once per stage.
          EXPECT_NEAR(testing::Tone(out, hz, kRate), expected, 0.06f * expected + 1e-3f)
              << hz << " Hz, type " << static_cast<int>(type) << ", slope "
              << static_cast<int>(slope) << ", resonance " << resonance;
        }
      }
    }
  }
}

TEST(FilterTest, FallsAtItsSlope) {
  for (size_t i = 0; i < std::size(kSlopes); ++i) {
    // Per octave, well above the cutoff and well below it.
    const auto falls = [&](FilterType type) {
      const FilterSettings settings{type, kSlopes[i], kCutoff, 0.3f};
      return std::pair(Db(16000.0f, settings) - Db(32000.0f, settings),
                       Db(62.5f, settings) - Db(31.25f, settings));
    };
    const float slope = kDbPerOctave[i];
    const auto low = falls(FilterType::kLowPass);
    EXPECT_NEAR(low.first, slope, 0.5f);
    EXPECT_NEAR(low.second, 0.0f, 0.5f);
    const auto high = falls(FilterType::kHighPass);
    EXPECT_NEAR(high.first, 0.0f, 0.5f);
    EXPECT_NEAR(high.second, slope, 0.5f);
    const auto band = falls(FilterType::kBandPass);
    EXPECT_NEAR(band.first, slope / 2, 0.5f);
    EXPECT_NEAR(band.second, slope / 2, 0.5f);
  }
}

TEST(FilterTest, ANotchRemovesOnlyWhatIsAroundTheCutoff) {
  for (FilterSlope slope : kSlopes) {
    const FilterSettings settings{FilterType::kNotch, slope, kCutoff, 0.5f};
    EXPECT_LT(Filter::Magnitude(kCutoff, settings), 1e-3f);
    EXPECT_GT(Filter::Magnitude(20.0f, settings), 0.95f);
    EXPECT_GT(Filter::Magnitude(20000.0f, settings), 0.95f);
    // Resonance narrows it, whatever the slope.
    const auto at = [&](float resonance) {
      return Filter::Magnitude(1.5f * kCutoff, {FilterType::kNotch, slope, kCutoff, resonance});
    };
    EXPECT_GT(at(1.0f), 0.9f);
    EXPECT_LT(at(0.0f), 0.5f);
  }
  // A steeper one is wider.
  EXPECT_LT(Db(1500.0f, {FilterType::kNotch, FilterSlope::k48, kCutoff, 0.5f}),
            Db(1500.0f, {FilterType::kNotch, FilterSlope::k12, kCutoff, 0.5f}) - 6.0f);
}

// So a steeper slope never turns the peak up or down.
TEST(FilterTest, ResonanceIsAsLoudAtEverySlope) {
  for (FilterType type : {FilterType::kLowPass, FilterType::kHighPass, FilterType::kBandPass}) {
    for (FilterSlope slope : kSlopes) {
      EXPECT_NEAR(Db(kCutoff, {type, slope, kCutoff, 0.0f}), -6.0f, 0.1f);
      EXPECT_NEAR(Db(kCutoff, {type, slope, kCutoff, 1.0f}), 20.0f, 0.1f);
    }
  }
}

TEST(FilterTest, WithoutResonanceNothingRisesByADecibel) {
  for (FilterType type : kTypes)
    for (FilterSlope slope : kSlopes)
      for (float hz = 20.0f; hz < 20000.0f; hz *= 1.05f)
        EXPECT_LT(Db(hz, {type, slope, kCutoff, 0.0f}), 1.0f) << hz;
}

TEST(FilterTest, ChangingTypeOrSlopeDoesNotClick) {
  const float smoothing = Approach(0.02f, 0.01f, kRate);
  for (FilterType from_type : kTypes) {
    for (FilterSlope from_slope : kSlopes) {
      for (FilterType to_type : kTypes) {
        for (FilterSlope to_slope : kSlopes) {
          const FilterSettings from{from_type, from_slope, kCutoff, 0.5f};
          const FilterSettings to{to_type, to_slope, kCutoff, 0.5f};
          for (int quarter = 0; quarter < 4; ++quarter) {
            Filter filter;
            const int change = 4800 + quarter * 120;  // Quarters of a cycle at 100 Hz.
            std::vector<float> out;
            for (int i = 0; i < change + 480; ++i) {
              const float sample =
                  filter.Process(Sine(100.0f, i), i < change ? from : to, kRate, smoothing);
              if (i >= change - 1) out.push_back(sample);
            }
            // The sine itself moves by 0.013.
            EXPECT_LT(testing::LargestStep(out), 0.03f)
                << static_cast<int>(from_type) << "/" << static_cast<int>(from_slope) << " to "
                << static_cast<int>(to_type) << "/" << static_cast<int>(to_slope);
          }
        }
      }
    }
  }
}

// A note would otherwise start with the end of the last one's change.
TEST(FilterTest, ASteeperSlopeBringsBackNoOldSound) {
  Filter filter;
  FilterSettings settings{FilterType::kLowPass, FilterSlope::k48, 1000.0f, 0.0f};
  const auto play = [&](float in) {
    float most = 0.0f;
    for (int i = 0; i < 48000; ++i)
      most = std::max(most, std::abs(filter.Process(in, settings, 48000.0f, 0.005f)));
    return most;
  };
  EXPECT_GT(play(1.0f), 0.9f);
  settings.slope = FilterSlope::k12;
  play(1.0f);
  play(0.0f);
  settings.slope = FilterSlope::k48;
  EXPECT_LT(play(0.0f), 1e-6f);
}

TEST(FilterTest, ResetForgetsTheLastTypeAndSlope) {
  const FilterSettings low{FilterType::kLowPass, FilterSlope::k12, kCutoff, 0.5f};
  const FilterSettings high{FilterType::kHighPass, FilterSlope::k48, kCutoff, 0.5f};
  Filter used, fresh;
  for (int i = 0; i < 1000; ++i) used.Process(Sine(300.0f, i), low, kRate, 0.005f);
  used.Reset();
  for (int i = 0; i < 1000; ++i)
    ASSERT_EQ(used.Process(Sine(300.0f, i), high, kRate, 0.005f),
              fresh.Process(Sine(300.0f, i), high, kRate, 0.005f))
        << i;
}

}  // namespace
}  // namespace audio
