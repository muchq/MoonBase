#include "domains/media/apps/moonquake/kick.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <vector>

#include "domains/media/libs/audio/testing/signal.h"

namespace moonquake {
namespace {

using audio::testing::LargestStep;
using audio::testing::Peak;
using audio::testing::Tone;

constexpr float kRate = 48000.0f;

int Samples(float seconds) { return static_cast<int>(std::lround(seconds * kRate)); }

std::vector<float> Play(Kick& kick, float level_db, float seconds) {
  std::vector<float> out(static_cast<size_t>(Samples(seconds)));
  for (float& sample : out) sample = kick.Next(level_db);
  return out;
}
std::vector<float> Play(const Patch& patch, float seconds, const Hit& hit = {}) {
  Kick kick;
  kick.Prepare(kRate);
  kick.Strike(patch, hit);
  return Play(kick, patch.level_db, seconds);
}

// Only the body, and as loud as it gets.
Patch Body() {
  Patch patch;
  patch.click = 0.0f;
  patch.level_db = 0.0f;
  return patch;
}

float Rms(const std::vector<float>& samples) {
  double sum = 0;
  for (float s : samples) sum += s * s;
  return static_cast<float>(std::sqrt(sum / static_cast<double>(samples.size())));
}

TEST(HertzTest, FallsFromTheDropToTheTuneAndStays) {
  Patch patch;
  patch.tune_hz = 50.0f;
  patch.drop_semitones = 24.0f;
  patch.drop_s = 0.1f;
  for (float curve : {0.0f, 0.5f, 1.0f}) {
    patch.drop_curve = curve;
    EXPECT_NEAR(Hertz(patch, {}, 0.0f), 200.0f, 0.01f) << curve;
    EXPECT_NEAR(Hertz(patch, {}, 0.1f), 50.0f, 0.01f) << curve;
    EXPECT_NEAR(Hertz(patch, {}, 3.0f), 50.0f, 0.01f) << curve;
    float before = 201.0f;
    for (float at = 0.0f; at < 0.1f; at += 0.01f) {
      EXPECT_LT(Hertz(patch, {}, at), before) << curve << " " << at;
      before = Hertz(patch, {}, at);
    }
  }
  patch.drop_curve = 0.0f;
  EXPECT_NEAR(Hertz(patch, {}, 0.05f), 100.0f, 0.1f);  // Evenly, to the ear.
}

TEST(HertzTest, MoreCurveFallsSooner) {
  Patch patch;
  float before = 1e9f;
  for (float curve : {0.0f, 0.001f, 0.1f, 0.5f, 1.0f}) {
    patch.drop_curve = curve;
    const float hz = Hertz(patch, {}, 0.3f * patch.drop_s);
    EXPECT_LT(hz, before) << curve;
    before = hz;
  }
}

TEST(HertzTest, OnlyKeyTrackFollowsTheKeys) {
  Patch patch;
  EXPECT_EQ(Hertz(patch, {60}, 1.0f), Hertz(patch, {kRoot}, 1.0f));
  EXPECT_NEAR(Hertz(patch, {60}, 1.0f), patch.tune_hz, 0.01f);
  patch.key_track = true;
  EXPECT_NEAR(Hertz(patch, {kRoot}, 1.0f), patch.tune_hz, 0.01f);
  EXPECT_NEAR(Hertz(patch, {kRoot + 12}, 1.0f), 2.0f * patch.tune_hz, 0.01f);
  EXPECT_NEAR(Hertz(patch, {kRoot - 12}, 0.0f), Hertz(patch, {kRoot}, 0.0f) / 2.0f, 0.1f);
}

// So that the curve in the picture is the pitch you hear.
TEST(KickTest, EachCycleIsAsLongAsHertzSays) {
  const auto patch = Body();
  const auto out = Play(patch, Length(patch));
  std::vector<float> rises;  // When it crosses zero on the way up.
  for (size_t i = 1; i < out.size(); ++i)
    if (out[i - 1] < 0.0f && out[i] >= 0.0f)
      rises.push_back((static_cast<float>(i - 1) + out[i - 1] / (out[i - 1] - out[i])) / kRate);
  ASSERT_GT(rises.size(), 12u);
  for (size_t i = 1; i < rises.size(); ++i) {
    double turns = 0;
    constexpr int kSteps = 200;
    for (int step = 0; step < kSteps; ++step)
      turns += Hertz(patch, {},
                     std::lerp(rises[i - 1], rises[i], (static_cast<float>(step) + 0.5f) / kSteps));
    EXPECT_NEAR(turns / kSteps * (rises[i] - rises[i - 1]), 1.0, 0.01) << rises[i];
  }
}

TEST(KickTest, TheBodySwingsAsFarAsLoudnessSays) {
  for (float drive : {0.0f, 24.0f}) {
    for (float velocity : {0.3f, 1.0f}) {
      auto patch = Body();
      patch.drive_db = drive;
      const Hit hit{kRoot, velocity};
      const auto out = Play(patch, Length(patch), hit);
      float closest = 1.0f;  // Over one part in ten of the kick.
      const size_t part = out.size() / 10;
      for (size_t i = 0; i < out.size(); ++i) {
        const float room = Loudness(patch, hit, static_cast<float>(i) / kRate) - std::abs(out[i]);
        ASSERT_GE(room, -1e-4f) << i;
        closest = std::min(closest, room);
        if (i % part != part - 1) continue;
        EXPECT_LT(closest, 0.02f) << i;
        closest = 1.0f;
      }
    }
  }
}

TEST(LoudnessTest, HoldsThenDecaysToNothing) {
  Patch patch;
  patch.hold_s = 0.1f;
  patch.decay_s = 0.2f;
  patch.decay_curve = 0.0f;
  patch.drive_db = 0.0f;
  EXPECT_NEAR(Loudness(patch, {}, 0.0f), std::tanh(1.0f), 1e-4f);
  EXPECT_NEAR(Loudness(patch, {}, 0.1f), std::tanh(1.0f), 1e-4f);
  EXPECT_NEAR(Loudness(patch, {}, 0.2f), std::tanh(0.5f), 1e-4f);
  EXPECT_EQ(Loudness(patch, {}, 0.3f), 0.0f);
  EXPECT_EQ(Loudness(patch, {}, 9.0f), 0.0f);
  patch.decay_curve = 1.0f;
  EXPECT_LT(Loudness(patch, {}, 0.2f), 0.05f);
}

TEST(KickTest, EndsWhenItsLengthIsOver) {
  auto patch = Body();
  EXPECT_NEAR(Length(patch), patch.hold_s + patch.decay_s, 1e-6f);
  Kick kick;
  kick.Prepare(kRate);
  EXPECT_TRUE(kick.idle());
  kick.Strike(patch, {});
  EXPECT_FALSE(kick.idle());
  const auto out = Play(kick, 0.0f, Length(patch) - 0.02f);
  EXPECT_FALSE(kick.idle());
  EXPECT_GT(Peak({out.end() - Samples(0.02f), out.end()}), 0.01f);
  Play(kick, 0.0f, 0.021f);
  EXPECT_TRUE(kick.idle());
  EXPECT_EQ(Peak(Play(kick, 0.0f, 0.1f)), 0.0f);
}

TEST(KickTest, AClickCanOutlastTheBody) {
  Patch patch;
  patch.hold_s = 0.0f;
  patch.decay_s = 0.03f;
  patch.click = 1.0f;
  patch.click_s = 0.1f;
  EXPECT_NEAR(Length(patch), 0.1f, 1e-6f);
  const auto out = Play(patch, 0.1f);
  EXPECT_GT(Peak({out.begin() + Samples(0.05f), out.end()}), 0.001f);
  patch.click = 0.0f;  // Unheard, so it doesn't count.
  EXPECT_NEAR(Length(patch), 0.03f, 1e-6f);
}

TEST(KickTest, TheClickIsOnlyOnTheFront) {
  for (auto type : {ClickType::kTick, ClickType::kNoise}) {
    auto with = Body();
    const auto plain = Play(with, Length(with));
    with.click = 1.0f;
    with.click_type = type;
    const auto out = Play(with, Length(with));
    float apart = 0.0f;
    const int end = Samples(with.click_s);
    for (int i = 0; i < static_cast<int>(out.size()); ++i) {
      const auto at = static_cast<size_t>(i);
      if (i < end) apart = std::max(apart, std::abs(out[at] - plain[at]));
      if (i > end) ASSERT_EQ(out[at], plain[at]) << i;
    }
    EXPECT_GT(apart, 0.2f);
  }
}

TEST(KickTest, ATickSoundsAtItsTone) {
  Patch patch;
  patch.click_type = ClickType::kTick;
  patch.click = 1.0f;
  patch.click_hz = 4000.0f;
  patch.click_s = 0.05f;
  patch.drop_semitones = 0.0f;
  const auto out = Play(patch, 0.05f);
  EXPECT_GT(Tone(out, 4000.0f, kRate), 5.0f * Tone(out, 3000.0f, kRate));
  EXPECT_GT(Tone(out, 4000.0f, kRate), 5.0f * Tone(out, 5000.0f, kRate));
}

// Or turning Tone, or a session at 96 kHz, would change how loud the click is.
TEST(KickTest, NoiseIsAboutAsLoudAtAnyToneAndRate) {
  Patch patch;
  patch.click = 1.0f;
  patch.click_s = 0.1f;
  patch.hold_s = 0.0f;
  patch.decay_s = 0.03f;
  std::vector<float> levels;
  for (float rate : {44100.0f, 96000.0f}) {
    for (float hz : {1000.0f, 3000.0f, 8000.0f}) {
      patch.click_hz = hz;
      Kick kick;
      kick.Prepare(rate);
      kick.Strike(patch, {});
      std::vector<float> out(static_cast<size_t>(0.08f * rate));
      for (float& sample : out) sample = kick.Next(0.0f);
      out.erase(out.begin(), out.begin() + static_cast<int>(0.03f * rate));  // The body.
      levels.push_back(Rms(out));
    }
  }
  const auto [least, most] = std::ranges::minmax(levels);
  EXPECT_GT(least, 0.02f);
  EXPECT_LT(most, 1.6f * least);
}

TEST(KickTest, DriveThickensAndStaysInRange) {
  auto patch = Body();
  float before = 0.0f;
  for (float drive : {0.0f, 6.0f, 12.0f, 24.0f}) {
    patch.drive_db = drive;
    const auto out = Play(patch, Length(patch));
    EXPECT_GT(Rms(out), before) << drive;
    EXPECT_LE(Peak(out), 1.0f);
    before = Rms(out);
  }
}

TEST(KickTest, VelocityIsHowMuchSofterASoftHitIs) {
  auto patch = Body();
  const auto quietly = [&] { return Peak(Play(patch, 0.4f, {kRoot, 0.25f})); };
  const float full = Peak(Play(patch, 0.4f));
  patch.velocity = 0.0f;
  EXPECT_EQ(quietly(), full);
  patch.velocity = 0.5f;
  const float half = quietly();
  patch.velocity = 1.0f;
  EXPECT_LT(half, 0.95f * full);
  EXPECT_LT(quietly(), 0.8f * half);
}

TEST(KickTest, ASoftHitHasASoftClickToo) {
  Patch patch;
  patch.velocity = 1.0f;
  patch.click = 1.0f;
  EXPECT_LT(Peak(Play(patch, 0.4f, {kRoot, 0.05f})), 0.25f);
}

TEST(KickTest, EveryHitIsTheSame) {
  const Patch patch;  // With noise in it.
  Kick kick;
  kick.Prepare(kRate);
  kick.Strike(patch, {});
  const auto first = Play(kick, patch.level_db, 0.5f);
  EXPECT_GT(Peak(first), 0.3f);
  kick.Strike(patch, {});
  EXPECT_EQ(Play(kick, patch.level_db, 0.5f), first);
  kick.Strike(patch, {});
  Play(kick, patch.level_db, 0.1f);
  kick.Silence();
  EXPECT_TRUE(kick.idle());
  EXPECT_EQ(kick.Next(patch.level_db), 0.0f);
  kick.Strike(patch, {});
  EXPECT_EQ(Play(kick, patch.level_db, 0.5f), first);
}

// Wherever in the last one it lands, whatever has changed, and however many at once.
TEST(KickTest, AStrikeOverTheLastDoesNotClick) {
  auto patch = Body();
  patch.drop_semitones = 0.0f;  // Or its own first cycles move fast.
  patch.hold_s = 0.2f;
  auto other = patch;
  other.drive_db = 24.0f;
  const float step = LargestStep(Play(other, 0.4f));
  for (float after : {0.0f, 0.052f, 0.056f, 0.06f, 0.065f}) {
    Kick kick;
    kick.Prepare(kRate);
    kick.Strike(patch, {});
    auto out = Play(kick, 0.0f, 0.02f + after);
    for (int i = 0; i < 3; ++i) kick.Strike(other, {});
    const auto rest = Play(kick, 0.0f, 0.6f);
    out.insert(out.end(), rest.begin(), rest.end());
    // As fast as the new hit moves, and as much again as the last makes way for it.
    EXPECT_LT(LargestStep(out), 2.2f * step) << after;
    EXPECT_LE(Peak(out), 1.0f);
    EXPECT_TRUE(kick.idle());
  }
}

TEST(KickTest, TheLevelMovesWithoutAClickDuringAHit) {
  auto patch = Body();
  patch.drop_semitones = 0.0f;
  patch.hold_s = 0.5f;
  const float step = LargestStep(Play(patch, 0.4f));
  Kick kick;
  kick.Prepare(kRate);
  kick.Strike(patch, {});
  auto out = Play(kick, 0.0f, 0.105f);
  const auto rest = Play(kick, kSilentDb, 0.4f);
  out.insert(out.end(), rest.begin(), rest.end());
  EXPECT_LT(LargestStep(out), 2.0f * step);
  EXPECT_LT(std::abs(out.back()), 1e-4f);  // Off is off.
}

TEST(KickTest, BendMovesThePitch) {
  auto patch = Body();
  patch.drop_semitones = 0.0f;
  patch.hold_s = 0.5f;
  Kick kick;
  kick.Prepare(kRate);
  kick.Bend(12.0f);
  kick.Strike(patch, {});
  const auto out = Play(kick, 0.0f, 0.5f);
  EXPECT_GT(Tone(out, 2.0f * patch.tune_hz, kRate), 10.0f * Tone(out, patch.tune_hz, kRate));
}

}  // namespace
}  // namespace moonquake
