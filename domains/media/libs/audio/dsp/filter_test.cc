#include "domains/media/libs/audio/dsp/filter.h"

#include <gtest/gtest.h>

#include <cmath>
#include <numbers>
#include <vector>

#include "domains/media/libs/audio/testing/signal.h"

namespace audio {
namespace {

constexpr float kRate = 48000.0f;

// Editors draw Magnitude, so it has to be what the filter does.
TEST(LowPassTest, MagnitudeIsWhatTheFilterDoes) {
  for (float resonance : {0.0f, 0.5f, 1.0f}) {
    for (float hz : {100.0f, 1000.0f, 2000.0f}) {
      LowPass filter;
      std::vector<float> out(24000);
      for (int i = 0; i < 48000; ++i) {
        const float in = static_cast<float>(std::sin(2 * std::numbers::pi * hz * i / kRate));
        const float sample = filter.Process(in, 1000.0f, resonance, kRate);
        if (i >= 24000) out[static_cast<size_t>(i - 24000)] = sample;
      }
      const float expected = LowPass::Magnitude(hz, 1000.0f, resonance);
      EXPECT_NEAR(testing::Tone(out, hz, kRate) / expected, 1.0f, 0.03f)
          << hz << " Hz, " << resonance;
    }
  }
  EXPECT_NEAR(LowPass::Magnitude(20.0f, 1000.0f, 0.5f), 1.0f, 0.01f);
  EXPECT_LT(LowPass::Magnitude(8000.0f, 1000.0f, 0.5f), 0.02f);
  EXPECT_GT(LowPass::Magnitude(1000.0f, 1000.0f, 1.0f),
            4 * LowPass::Magnitude(1000.0f, 1000.0f, 0.0f));
}

}  // namespace
}  // namespace audio
