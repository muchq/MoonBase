#include "domains/media/apps/multienvelope/envelope.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace multienvelope {
namespace {

constexpr float kRate = 1000.0f;

std::vector<float> Play(Envelope& envelope, const Timed& timed, int samples) {
  std::vector<float> out;
  for (int i = 0; i < samples; ++i) out.push_back(envelope.Next(timed, kRate));
  return out;
}

float LargestStep(const std::vector<float>& samples, float from) {
  float step = 0.0f, last = from;
  for (const float sample : samples) {
    step = std::max(step, std::abs(sample - last));
    last = sample;
  }
  return step;
}

// Up in 0.1 s, down to a half by 0.3 s, where it holds, and out by 0.5 s.
const Timed kHeld{Shape({{0.0f, 0.0f}, {0.2f, 1.0f}, {0.6f, 0.5f}, {1.0f, 0.0f}}, 2), 0.5f};
const Timed kRamp{Shape{{0.0f, 0.0f}, {1.0f, 1.0f}}, 0.1f};
const Timed kPluck{Shape{{0.0f, 1.0f}, {1.0f, 0.0f}}, 0.1f};

TEST(EnvelopeTest, RestsWhereTheShapeEnds) {
  Envelope envelope;
  EXPECT_EQ(Play(envelope, kHeld, 3), std::vector<float>(3, 0.0f));
  EXPECT_EQ(Play(envelope, kRamp, 3), std::vector<float>(3, 1.0f));
  EXPECT_LT(envelope.place(), 0.0f);
}

TEST(EnvelopeTest, ANoteFollowsTheShapeFromItsSample) {
  Envelope envelope;
  envelope.Strike(kHeld, kRate);
  const auto out = Play(envelope, kHeld, 300);
  EXPECT_EQ(out[0], 0.0f);
  EXPECT_NEAR(out[50], 0.5f, 1e-4f);
  EXPECT_NEAR(out[100], 1.0f, 1e-4f);
  EXPECT_NEAR(out[200], 0.75f, 1e-4f);
}

TEST(EnvelopeTest, HoldsWhileAKeyIsDownAndPlaysTheRestOnceItIsUp) {
  Envelope envelope;
  envelope.Strike(kHeld, kRate);
  const auto held = Play(envelope, kHeld, 1000);
  EXPECT_NEAR(held[300], 0.5f, 1e-4f);
  EXPECT_EQ(held[999], held[400]);
  EXPECT_NEAR(envelope.place(), 2.0f, 1e-6f);
  envelope.Release(kHeld, kRate);
  const auto let_go = Play(envelope, kHeld, 300);
  EXPECT_NEAR(let_go[0], 0.5f, 1e-4f);
  EXPECT_NEAR(let_go[100], 0.25f, 1e-4f);
  EXPECT_EQ(let_go[200], 0.0f);
  EXPECT_LT(envelope.place(), 0.0f);
}

TEST(EnvelopeTest, SaysHowFarAlongItIs) {
  Envelope envelope;
  envelope.Strike(kHeld, kRate);
  Play(envelope, kHeld, 150);  // Half way from the top to the hold.
  EXPECT_NEAR(envelope.place(), 1.25f, 1e-3f);
}

TEST(EnvelopeTest, OneThatHoldsNowherePlaysThroughWhateverTheKeysDo) {
  Envelope held, let_go;
  held.Strike(kRamp, kRate);
  let_go.Strike(kRamp, kRate);
  let_go.Release(kRamp, kRate);
  const auto expected = Play(held, kRamp, 150);
  EXPECT_EQ(Play(let_go, kRamp, 150), expected);
  EXPECT_NEAR(expected[50], 0.5f, 1e-4f);
  EXPECT_EQ(expected[149], 1.0f);
}

TEST(EnvelopeTest, AKeyLetGoEarlyStartsTheRestFromWhereItIs) {
  Envelope envelope;
  envelope.Strike(kHeld, kRate);
  const auto up = Play(envelope, kHeld, 80);  // At 0.8, on the way up.
  envelope.Release(kHeld, kRate);
  const auto down = Play(envelope, kHeld, 250);
  EXPECT_LT(LargestStep(down, up.back()), 0.02f);
  EXPECT_LT(down[1], down[0]);
  // The rest of the shape takes 0.2 s, and so does this.
  EXPECT_GT(down[150], 0.1f);
  EXPECT_EQ(down[201], 0.0f);
}

TEST(EnvelopeTest, ASecondNoteCarriesOnUpFromWhereItIs) {
  Envelope envelope;
  envelope.Strike(kHeld, kRate);
  Play(envelope, kHeld, 1000);
  envelope.Release(kHeld, kRate);
  const auto falling = Play(envelope, kHeld, 100);  // To a quarter.
  envelope.Strike(kHeld, kRate);
  const auto again = Play(envelope, kHeld, 100);
  EXPECT_NEAR(again[0], falling.back(), 0.02f);
  EXPECT_LT(LargestStep(again, falling.back()), 0.02f);
  // It had a quarter of the way less to go.
  EXPECT_NEAR(again[75], 1.0f, 0.02f);
}

// Skipping to the level it is at would skip all of a shape that ends there.
TEST(EnvelopeTest, AShapeThatStartsAwayFromItsRestAlwaysStartsAtItsStart) {
  Envelope envelope;
  envelope.Strike(kPluck, kRate);
  const auto first = Play(envelope, kPluck, 60);
  EXPECT_EQ(first[0], 1.0f);
  EXPECT_NEAR(first[50], 0.5f, 1e-4f);
  envelope.Strike(kPluck, kRate);
  const auto again = Play(envelope, kPluck, 60);
  EXPECT_EQ(again[0], 1.0f);
  EXPECT_NEAR(again[50], 0.5f, 1e-4f);
}

// A shape that dips and comes back, as for ducking: it rests at the top.
TEST(EnvelopeTest, ASecondNoteCarriesOnDownADipFromWhereItIs) {
  const Timed dip{Shape{{0.0f, 1.0f}, {0.2f, 0.0f}, {1.0f, 1.0f}}, 0.5f};
  Envelope envelope;
  EXPECT_EQ(envelope.Next(dip, kRate), 1.0f);
  envelope.Strike(dip, kRate);
  const auto first = Play(envelope, dip, 300);  // Half way back up.
  EXPECT_EQ(first[0], 1.0f);
  EXPECT_NEAR(first[100], 0.0f, 1e-4f);
  EXPECT_NEAR(first.back(), 0.5f, 0.01f);
  envelope.Strike(dip, kRate);
  const auto again = Play(envelope, dip, 60);
  EXPECT_LT(LargestStep(again, first.back()), 0.02f);
  EXPECT_NEAR(again[50], 0.0f, 0.02f);
}

TEST(EnvelopeTest, ALevelTheShapeNeverPassesStartsItAtItsStart) {
  // It rests at 0 and starts there, but a release can leave it above all that comes before
  // the hold.
  const Timed low{Shape({{0.0f, 0.0f}, {0.5f, 0.2f}, {1.0f, 0.0f}}, 1), 0.1f};
  Envelope envelope;
  envelope.Strike(kRamp, kRate);
  Play(envelope, kRamp, 200);  // Resting at 1.
  envelope.Strike(low, kRate);
  EXPECT_EQ(envelope.Next(low, kRate), 0.0f);
}

TEST(EnvelopeTest, AStretchOfNoLengthIsAStep) {
  const Timed gate{Shape({{0.0f, 0.0f}, {0.0f, 1.0f}, {0.5f, 1.0f}, {0.5f, 0.0f}, {1.0f, 0.0f}}),
                   0.1f};
  Envelope envelope;
  envelope.Strike(gate, kRate);
  const auto out = Play(envelope, gate, 100);
  EXPECT_EQ(out[0], 1.0f);
  EXPECT_EQ(out[49], 1.0f);
  EXPECT_EQ(out[50], 0.0f);
}

TEST(EnvelopeTest, AResetPutsItAtRestAtOnce) {
  Envelope envelope;
  envelope.Strike(kHeld, kRate);
  Play(envelope, kHeld, 100);
  envelope.Reset();
  EXPECT_EQ(envelope.Next(kHeld, kRate), 0.0f);
  EXPECT_LT(envelope.place(), 0.0f);
}

TEST(EnvelopeTest, AShapeThatChangesUnderItIsStillPlayed) {
  Envelope envelope;
  envelope.Strike(kHeld, kRate);
  Play(envelope, kHeld, 1000);
  // Holding at a point that is no longer there.
  for (const float sample : Play(envelope, kRamp, 200)) {
    EXPECT_GE(sample, 0.0f);
    EXPECT_LE(sample, 1.0f);
  }
  EXPECT_LT(envelope.place(), 0.0f);
  // And at one that has moved along.
  envelope.Strike(kHeld, kRate);
  Play(envelope, kHeld, 1000);
  Timed longer = kHeld;
  longer.shape.Add(0.1f, 0.5f);
  EXPECT_EQ(Play(envelope, longer, 10).back(), 0.5f);
  EXPECT_NEAR(envelope.place(), 3.0f, 1e-6f);
}

TEST(EnvelopeTest, NoLengthAtAllIsOverAtOnce) {
  const Timed none{kHeld.shape, 0.0f};
  Envelope envelope;
  envelope.Strike(none, kRate);
  EXPECT_EQ(Play(envelope, none, 4).back(), 0.5f);  // Holding.
  envelope.Release(none, kRate);
  const auto out = Play(envelope, none, 4);
  for (const float sample : out) EXPECT_TRUE(std::isfinite(sample));
  EXPECT_EQ(out.back(), 0.0f);
}

TEST(AdsrTest, IsAShapeThatHoldsAtItsSustain) {
  const auto timed = ShapeOf({.attack_s = 0.1f,
                              .decay_s = 0.2f,
                              .sustain = 0.4f,
                              .release_s = 0.7f,
                              .attack_bend = 0.1f,
                              .decay_bend = -0.2f,
                              .release_bend = -0.3f});
  EXPECT_FLOAT_EQ(timed.seconds, 1.0f);
  ASSERT_EQ(timed.shape.size(), 4);
  EXPECT_EQ(timed.shape[0], (Point{0.0f, 0.0f, 0.1f}));
  EXPECT_EQ(timed.shape[1], (Point{0.1f, 1.0f, -0.2f}));
  EXPECT_FLOAT_EQ(timed.shape[2].x, 0.3f);
  EXPECT_EQ(timed.shape[2].y, 0.4f);
  EXPECT_EQ(timed.shape[2].bend, -0.3f);
  EXPECT_EQ(timed.shape[3], (Point{1.0f, 0.0f}));
  EXPECT_EQ(timed.shape.hold(), 2);
}

TEST(AdsrTest, PlaysEachStageForAsLongAsItSays) {
  const auto timed = ShapeOf({.attack_s = 0.05f,
                              .decay_s = 0.1f,
                              .sustain = 0.5f,
                              .release_s = 0.2f,
                              .attack_bend = 0.0f,
                              .decay_bend = 0.0f,
                              .release_bend = 0.0f});
  Envelope envelope;
  envelope.Strike(timed, kRate);
  const auto held = Play(envelope, timed, 400);
  EXPECT_NEAR(held[25], 0.5f, 1e-3f);
  EXPECT_NEAR(held[50], 1.0f, 1e-3f);
  EXPECT_NEAR(held[100], 0.75f, 1e-3f);
  EXPECT_NEAR(held[399], 0.5f, 1e-3f);
  envelope.Release(timed, kRate);
  const auto let_go = Play(envelope, timed, 250);
  EXPECT_NEAR(let_go[100], 0.25f, 1e-3f);
  EXPECT_EQ(let_go[201], 0.0f);
}

TEST(AdsrTest, NoTimeAtAllIsStillAShape) {
  const auto timed =
      ShapeOf({.attack_s = 0.0f, .decay_s = 0.0f, .sustain = 0.5f, .release_s = 0.0f});
  Envelope envelope;
  envelope.Strike(timed, kRate);
  EXPECT_EQ(envelope.Next(timed, kRate), 0.5f);
  envelope.Release(timed, kRate);
  EXPECT_EQ(Play(envelope, timed, 3).back(), 0.0f);
}

}  // namespace
}  // namespace multienvelope
