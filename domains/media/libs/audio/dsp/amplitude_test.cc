#include "domains/media/libs/audio/dsp/amplitude.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace audio {
namespace {

float Db(float gain) { return 20.0f * std::log10(gain); }

TEST(AmplitudeTest, ATonesIsTheHeightOfItsWaveAllAlong) {
  for (float rate : {44100.0f, 48000.0f, 96000.0f, 192000.0f})
    for (float hz : {20.0f, 40.0f, 100.0f, 1000.0f, 7000.0f, 15000.0f, 20000.0f}) {
      Amplitude amplitude;
      amplitude.Prepare(rate);
      const int settled = static_cast<int>(rate / 2.0f);
      float least = 10.0f, most = 0.0f;
      for (int i = 0; i < 2 * settled; ++i) {
        const auto wave = static_cast<float>(
            0.5 * std::sin(2.0 * std::numbers::pi * hz * static_cast<double>(i) / rate));
        const float now = amplitude.Next(wave, 0.0f);
        if (i < settled) continue;
        least = std::min(least, now);
        most = std::max(most, now);
      }
      EXPECT_NEAR(Db(least), Db(0.5f), 0.02f) << hz << " Hz at " << rate;
      EXPECT_NEAR(Db(most), Db(0.5f), 0.02f) << hz << " Hz at " << rate;
    }
}

TEST(AmplitudeTest, ItIsTheLouderSides) {
  const auto after = [](float left, float right) {
    Amplitude amplitude;
    amplitude.Prepare(48000.0f);
    float now = 0.0f;
    for (int i = 0; i < 4800; ++i) {
      const float wave = std::sin(static_cast<float>(i) * 0.1308997f);
      now = amplitude.Next(left * wave, right * wave);
    }
    return now;
  };
  EXPECT_NEAR(after(0.8f, 0.2f), 0.8f, 0.01f);
  EXPECT_NEAR(after(0.2f, 0.8f), 0.8f, 0.01f);
  // Not their sum, or a sound in the middle would count for more.
  EXPECT_NEAR(after(0.8f, 0.8f), 0.8f, 0.01f);
}

TEST(AmplitudeTest, AClickCountsAtOnceAndInFull) {
  Amplitude amplitude;
  amplitude.Prepare(48000.0f);
  EXPECT_EQ(amplitude.Next(0.0f, 0.0f), 0.0f);
  EXPECT_GE(amplitude.Next(0.0f, -0.7f), 0.7f);
}

TEST(AmplitudeTest, AResetForgetsTheSound) {
  Amplitude amplitude;
  amplitude.Prepare(48000.0f);
  amplitude.Next(1.0f, 1.0f);
  EXPECT_GT(amplitude.Next(0.0f, 0.0f), 0.0f);
  amplitude.Reset();
  EXPECT_EQ(amplitude.Next(0.0f, 0.0f), 0.0f);
}

}  // namespace
}  // namespace audio
