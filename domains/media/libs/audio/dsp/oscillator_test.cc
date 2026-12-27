#include "domains/media/libs/audio/dsp/oscillator.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace audio {
namespace {

constexpr float kRate = 48000.0f;

// The band-limited steps come out the same as smoothing the ideal wave with a
// triangle two samples wide, so that is the reference, taken 64 times a sample.
TEST(OscillatorTest, MatchesTheIdealWaveHoweverFastTheWidthMoves) {
  constexpr int kSamples = 24000;
  constexpr int kFine = 64;
  struct Case {
    Wave wave;
    float hz;
    float lfo_hz;
    float depth;
  };
  for (const Case& c :
       {Case{Wave::kPulse, 27.5f, 20.0f, 0.45f},  // Width outruns phase.
        Case{Wave::kPulse, 27.5f, 0.6f, 0.2f}, Case{Wave::kPulse, 2093.0f, 20.0f, 0.45f},
        Case{Wave::kPulse, 440.0f, 0.0f, 0.0f}, Case{Wave::kSaw, 2093.0f, 0.0f, 0.0f}}) {
    const float increment = c.hz / kRate;
    std::vector<float> widths;
    for (int n = 0; n <= kSamples; ++n) {
      const double cycle = std::fmod(n * static_cast<double>(c.lfo_hz) / kRate + 0.25, 1.0);
      const auto swing = static_cast<float>(1.0 - 4.0 * std::abs(cycle - 0.5));
      widths.push_back(std::clamp(0.7f + c.depth * swing, 0.5f, 0.95f));
    }
    const auto ideal = [&](double t) {
      const auto n = static_cast<size_t>(t);
      const double width = std::lerp(widths[n], widths[n + 1], t - static_cast<double>(n));
      const double phase = std::fmod(t * increment, 1.0);
      if (c.wave == Wave::kSaw) return 2 * phase - 1;
      return (phase < width ? 1.0 : -1.0) - (2 * width - 1);
    };
    Oscillator oscillator;
    double worst = 0;
    for (int n = 1; n < kSamples; ++n) {
      const float out = oscillator.Next(c.wave, increment, widths[static_cast<size_t>(n)]);
      const int at = n - 1;
      if (at < 2) continue;
      double smooth = 0;
      for (int i = -kFine; i < kFine; ++i) {
        const double offset = (i + 0.5) / kFine;
        smooth += ideal(at + offset) * (1 - std::abs(offset)) / kFine;
      }
      worst = std::max(worst, std::abs(out - smooth));
    }
    EXPECT_LT(worst, 0.03) << c.hz << " Hz, LFO " << c.lfo_hz;
  }
}

TEST(OscillatorTest, ThePulseFallsOnTheSampleItsCorrectionDoes) {
  // The phase gets nearer to the width than a float can tell, without reaching
  // it: MIDI note 73 at 44.1 kHz.
  Oscillator oscillator;
  float out = 0.0f;
  for (int n = 1; n <= 6902; ++n) out = oscillator.Next(Wave::kPulse, 0.012570641935f, 0.75f);
  EXPECT_NEAR(out, -0.5f, 1e-3f);
}

}  // namespace
}  // namespace audio
