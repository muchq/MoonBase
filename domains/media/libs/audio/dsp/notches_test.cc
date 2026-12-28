#include "domains/media/libs/audio/dsp/notches.h"

#include <gtest/gtest.h>

#include <cmath>
#include <numbers>
#include <vector>

#include "domains/media/libs/audio/testing/signal.h"

namespace audio {
namespace {

constexpr float kRate = 48000.0f;

class NotchesTest : public ::testing::Test {
 protected:
  // How loud a sine comes out, over how loud it went in.
  float Gain(float hz, float size = 0.01f) {
    Notches notches;
    std::vector<float> out;
    for (int i = 0; i < 28800; ++i) {
      const double turn = static_cast<double>(hz) * i / static_cast<double>(kRate);
      const float in = size * static_cast<float>(std::sin(2.0 * std::numbers::pi * turn));
      const float sample = notches.Process(in, settings, kRate, 1.0f);
      if (i >= 4800) out.push_back(sample);
    }
    return testing::Tone(out, hz, kRate) / size;
  }
  NotchesSettings settings{.cutoff_hz = 500.0f, .resonance = 0.4f};
};

TEST_F(NotchesTest, ItCutsThreeHolesAndLeavesTheRest) {
  for (float hz : {500.0f, 1450.0f, 3650.0f}) EXPECT_LT(Gain(hz), 0.03f) << hz;
  for (float hz : {60.0f, 850.0f, 2300.0f, 12000.0f}) EXPECT_GT(Gain(hz), 0.33f) << hz;
}

TEST_F(NotchesTest, TheyMoveTogether) {
  settings.cutoff_hz = 1000.0f;
  for (float hz : {1000.0f, 2900.0f, 7300.0f}) EXPECT_LT(Gain(hz), 0.03f) << hz;
  EXPECT_GT(Gain(500.0f), 0.4f);
}

TEST_F(NotchesTest, SteeperIsWiderAndResonanceNarrows) {
  const float gentle = Gain(400.0f);
  settings.slope = FilterSlope::k24;
  EXPECT_LT(Gain(400.0f), 0.8f * gentle);
  settings.slope = FilterSlope::k12;
  settings.resonance = 0.9f;
  EXPECT_GT(Gain(400.0f), 1.2f * gentle);
}

TEST_F(NotchesTest, TheCurveIsWhatItDoes) {
  for (float drive : {0.0f, 12.0f}) {
    settings.drive_db = drive;
    for (float hz : {60.0f, 300.0f, 850.0f, 2300.0f, 5000.0f})
      EXPECT_NEAR(Gain(hz, 0.001f) / Notches::Magnitude(hz, settings), 1.0f, 0.05f)
          << hz << " " << drive;
  }
}

TEST_F(NotchesTest, DrivingItHardThickensMoreThanItLoudens) {
  const float before = Gain(850.0f, 1.0f);
  settings.drive_db = 24.0f;
  const float after = Gain(850.0f, 1.0f);
  EXPECT_GT(after, 0.7f * before);
  EXPECT_LT(after, 1.6f * before);
}

}  // namespace
}  // namespace audio
