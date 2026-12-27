#include "domains/media/libs/audio/dsp/envelope.h"

#include <gtest/gtest.h>

namespace audio {
namespace {

constexpr float kRate = 48000.0f;

TEST(EnvelopeTest, StagesTakeTheTimeTheySay) {
  const Envelope::Settings settings{
      .attack_s = 0.1f, .decay_s = 0.2f, .sustain = 0.5f, .release_s = 0.3f};
  Envelope envelope;
  const auto run = [&](float seconds) {
    float level = 0;
    for (int i = 0; i < static_cast<int>(seconds * kRate); ++i)
      level = envelope.Next(settings, kRate);
    return level;
  };

  envelope.Gate(true);
  EXPECT_LT(run(0.09f), 1.0f);
  EXPECT_NEAR(run(0.0102f), 1.0f, 0.01f);
  EXPECT_NEAR(run(0.2f), 0.5f, 0.002f);
  EXPECT_NEAR(run(1.0f), 0.5f, 0.001f);
  envelope.Gate(false);
  run(0.2f);
  EXPECT_FALSE(envelope.idle());
  run(0.1f);
  EXPECT_TRUE(envelope.idle());
}

TEST(EnvelopeTest, RestartingMidReleaseDoesNotJump) {
  const Envelope::Settings settings{
      .attack_s = 0.01f, .decay_s = 0.3f, .sustain = 1.0f, .release_s = 0.1f};
  Envelope envelope;
  envelope.Gate(true);
  for (int i = 0; i < 4800; ++i) envelope.Next(settings, kRate);
  envelope.Gate(false);
  float last = 0;
  for (int i = 0; i < 480; ++i) last = envelope.Next(settings, kRate);
  ASSERT_GT(last, 0.1f);
  envelope.Gate(true);
  EXPECT_NEAR(envelope.Next(settings, kRate), last, 0.01f);
}

}  // namespace
}  // namespace audio
