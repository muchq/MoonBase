#include "domains/media/libs/audio/dsp/drive.h"

#include <gtest/gtest.h>

#include <cmath>
#include <numbers>
#include <vector>

#include "domains/media/libs/audio/testing/signal.h"

namespace audio {
namespace {

constexpr float kRate = 48000.0f;

float Sine(int i) {
  return 0.5f * static_cast<float>(std::sin(2 * std::numbers::pi * 100.0 * i / kRate));
}

// A narrow pulse at 100 Hz, centred: as far above zero as below, by area.
float Pulse(int i) { return i % 480 < 456 ? 0.1f : -1.9f; }

template <typename Wave>
std::vector<float> Settled(Wave wave, float gain) {
  Drive drive;
  std::vector<float> out;
  for (int i = 0; i < 96000; ++i) {
    const float sample = drive.Next(wave(i), gain, kRate);
    if (i >= 48000) out.push_back(sample);
  }
  return out;
}

TEST(DriveTest, WithoutGainItIsAPlainTanh) {
  Drive drive;
  for (int i = 0; i < 4800; ++i) ASSERT_EQ(drive.Next(Pulse(i), 1.0f, kRate), std::tanh(Pulse(i)));
}

TEST(DriveTest, GainAddsHarmonics) {
  const auto third = [](float gain) {
    const auto out = Settled(Sine, gain);
    return testing::Tone(out, 300.0f, kRate) / testing::Tone(out, 100.0f, kRate);
  };
  EXPECT_LT(third(1.0f), 0.03f);
  EXPECT_GT(third(4.0f), 0.1f);
  EXPECT_GT(third(16.0f), 0.25f);  // A square has a third.
}

// What going without oversampling costs: a 5 kHz sine's ninth harmonic folds
// down to 3 kHz.
TEST(DriveTest, PushedHighNotesAliasThisMuch) {
  const auto alias = [](float gain) {
    const auto high = [](int i) {
      return 0.5f * static_cast<float>(std::sin(2 * std::numbers::pi * 5000.0 * i / kRate));
    };
    const auto out = Settled(high, gain);
    return testing::Tone(out, 3000.0f, kRate) / testing::Tone(out, 5000.0f, kRate);
  };
  EXPECT_LT(alias(1.0f), 0.001f);
  EXPECT_LT(alias(4.0f), 0.01f);
  EXPECT_LT(alias(16.0f), 0.08f);
}

TEST(DriveTest, ALopsidedWaveStaysCentred) {
  const auto out = Settled(Pulse, 16.0f);
  float sum = 0.0f;
  for (float sample : out) sum += sample;
  EXPECT_LT(std::abs(sum / static_cast<float>(out.size())), 0.15f);
  EXPECT_GT(testing::Peak(out), 0.5f);
}

TEST(DriveTest, NeverLeavesTheRange) {
  for (float gain : {1.0f, 4.0f, 16.0f}) {
    Drive drive;
    // Flips as the offset settles, the worst moment for taking it away.
    for (int i = 0; i < 96000; ++i)
      ASSERT_LE(std::abs(drive.Next(i / 9600 % 2 == 0 ? 20.0f : -20.0f, gain, kRate)), 1.0f);
    for (int i = 0; i < 48000; ++i) ASSERT_LE(std::abs(drive.Next(Pulse(i), gain, kRate)), 1.0f);
  }
}

TEST(DriveTest, ResetForgetsTheOffset) {
  Drive used, fresh;
  for (int i = 0; i < 48000; ++i) used.Next(Pulse(i), 16.0f, kRate);
  used.Reset();
  for (int i = 0; i < 480; ++i)
    ASSERT_EQ(used.Next(Sine(i), 16.0f, kRate), fresh.Next(Sine(i), 16.0f, kRate));
}

TEST(DrivePairTest, TogetherTheySumToOneDrive) {
  for (float gain : {1.0f, 4.0f, 16.0f}) {
    Drive one;
    DrivePair pair;
    for (int i = 0; i < 96000; ++i) {
      const auto [a, b] = pair.Next({Pulse(i), Sine(i)}, 1.0f, gain, kRate);
      ASSERT_NEAR(a + b, one.Next(Pulse(i) + Sine(i), gain, kRate), 1e-3f) << gain << " " << i;
    }
  }
}

TEST(DrivePairTest, ApartALoudOneTurnsBothDownAlike) {
  DrivePair pair;
  const auto [loud, quiet] = pair.Next({8.0f, 0.8f}, 0.0f, 1.0f, kRate);
  EXPECT_NEAR(loud, 1.0f, 0.01f);
  EXPECT_NEAR(quiet / loud, 0.1f, 1e-4f);
}

TEST(DrivePairTest, OnesThatCancelAreStillHeldBackApart) {
  DrivePair pair;
  const auto [a, b] = pair.Next({20.0f, -20.0f}, 0.0f, 1.0f, kRate);
  EXPECT_NEAR(std::hypot(a, b), 1.0f, 0.01f);
}

TEST(DrivePairTest, NeverLeavesTheRange) {
  for (float together : {0.0f, 0.5f, 1.0f}) {
    DrivePair pair;
    for (int i = 0; i < 96000; ++i) {
      const float in = i / 9600 % 2 == 0 ? 20.0f : -20.0f;
      const auto [a, b] = pair.Next({in, 0.7f * in}, together, 16.0f, kRate);
      ASSERT_LE(std::sqrt(a * a + b * b + 2.0f * together * a * b), 1.0001f) << together << i;
    }
  }
}

TEST(DrivePairTest, ResetForgetsTheOffset) {
  DrivePair used, fresh;
  for (int i = 0; i < 48000; ++i) used.Next({Pulse(i), Pulse(i)}, 0.5f, 16.0f, kRate);
  used.Reset();
  for (int i = 0; i < 480; ++i)
    ASSERT_EQ(used.Next({Sine(i), Sine(i)}, 0.5f, 16.0f, kRate),
              fresh.Next({Sine(i), Sine(i)}, 0.5f, 16.0f, kRate));
}

}  // namespace
}  // namespace audio
