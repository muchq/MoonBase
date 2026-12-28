#include "domains/media/libs/audio/dsp/limiter.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <numbers>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "domains/media/libs/audio/testing/signal.h"

namespace audio {
namespace {

using testing::LargestStep;
using testing::Peak;
using testing::Tone;

constexpr float kRate = 48000.0f;
using Sound = std::vector<float>;

float Gain(float db) { return std::pow(10.0f, db / 20.0f); }
float Db(float gain) { return 20.0f * std::log10(gain); }

Sound Sine(float hz, float level, int samples, float phase = 0.0f, float rate = kRate) {
  Sound sound;
  for (int i = 0; i < samples; ++i)
    sound.push_back(level * std::sin(2.0f * std::numbers::pi_v<float> *
                                         std::fmod(hz * static_cast<float>(i) / rate, 1.0f) +
                                     phase));
  return sound;
}

Sound Noise(float level, int samples) {
  std::mt19937 random(1);
  std::uniform_real_distribution<float> any(-level, level);
  Sound sound(static_cast<size_t>(samples));
  std::ranges::generate(sound, [&] { return any(random); });
  return sound;
}

// In decibels, from 0 up.
float Reduction(const Limiter& limiter) { return Db(1.0f / limiter.gain()); }

Limiter Ready(const LimiterSettings& settings, float rate = kRate) {
  Limiter limiter;
  limiter.Prepare(rate);
  limiter.Follow(settings);
  return limiter;
}

// The same on both sides, from the first sample to the last to come out.
Sound Limit(Limiter& limiter, const Sound& in) {
  Sound out;
  for (float s : in) out.push_back(limiter.Next({s, s})[0]);
  for (int i = 0; i < limiter.latency(); ++i) out.push_back(limiter.Next({})[0]);
  out.erase(out.begin(), out.begin() + limiter.latency());
  return out;
}
Sound Limit(const LimiterSettings& settings, const Sound& in, float rate = kRate) {
  auto limiter = Ready(settings, rate);
  return Limit(limiter, in);
}

// The highest the wave through the samples goes, looking 16 times between each two
// through a far longer kernel than the limiter's own.
float TruePeak(const Sound& samples) {
  constexpr int kBetween = 16, kReach = 64;
  static const auto kKernels = [] {
    std::vector<Sound> kernels;
    for (int step = 0; step < kBetween; ++step) {
      auto& kernel = kernels.emplace_back();
      for (int tap = 1 - kReach; tap <= kReach; ++tap) {
        const double x = tap - static_cast<double>(step) / kBetween;
        const double turn = std::numbers::pi * x;
        const double window = std::pow(std::cos(turn / (2 * kReach + 2)), 2);
        kernel.push_back(static_cast<float>(x == 0 ? 1.0 : std::sin(turn) / turn * window));
      }
    }
    return kernels;
  }();
  Sound padded(kReach, 0.0f);
  padded.insert(padded.end(), samples.begin(), samples.end());
  padded.insert(padded.end(), kReach, 0.0f);
  float peak = 0.0f;
  for (size_t i = 0; i + 2 * kReach <= padded.size(); ++i)
    for (const auto& kernel : kKernels) {
      float sum = 0.0f;
      for (size_t tap = 0; tap < kernel.size(); ++tap) sum += kernel[tap] * padded[i + tap];
      peak = std::max(peak, std::abs(sum));
    }
  return peak;
}

// Loud things of every kind.
std::vector<std::pair<std::string, Sound>> Loud() {
  constexpr int kLength = 6000;
  Sound clicks(kLength, 0.0f), square, steps, sweep;
  for (size_t i = 100; i < clicks.size(); i += 977) clicks[i] = i % 2 == 0 ? 8.0f : -8.0f;
  for (int i = 0; i < kLength; ++i) square.push_back(i / 37 % 2 == 0 ? 3.0f : -3.0f);
  for (int i = 0; i < kLength; ++i) steps.push_back(i / 1500 % 2 == 0 ? 0.1f : 4.0f);
  for (int i = 0; i < kLength; ++i) {
    const float along = static_cast<float>(i) / kLength;
    sweep.push_back(4.0f *
                    std::sin(std::numbers::pi_v<float> * 0.45f * along * static_cast<float>(i)));
  }
  return {{"bass", Sine(41.0f, 4.0f, kLength)},
          {"middle", Sine(997.0f, 4.0f, kLength)},
          // Every sample is 3 dB below the wave's own peak.
          {"between samples", Sine(kRate / 4.0f, 4.0f, kLength, 0.785398f)},
          {"treble", Sine(19000.0f, 4.0f, kLength)},
          {"noise", Noise(6.0f, kLength)},
          {"clicks", clicks},
          {"square", square},
          {"steps", steps},
          {"sweep", sweep}};
}

const LimiterSettings kPulledDown{.threshold_db = -12.0f, .ceiling_db = -1.0f};

TEST(LimiterTest, NoSampleGoesOverTheCeiling) {
  for (const auto& [name, sound] : Loud())
    for (const bool automatic : {false, true})
      for (const float release : {0.001f, 0.1f}) {
        auto settings = kPulledDown;
        settings.automatic = automatic;
        settings.release_s = release;
        const float peak = Peak(Limit(settings, sound));
        EXPECT_LE(peak, Gain(-1.0f)) << name;
        EXPECT_GT(peak, Gain(-7.0f)) << name;  // It is still loud.
      }
}

// Nothing is cut off to stay under: the gain is already right for each sample. The
// quiet side shows what it was.
TEST(LimiterTest, TheGainAloneKeepsTheCeiling) {
  for (const auto& [name, sound] : Loud()) {
    auto limiter = Ready({.automatic = false, .release_s = 0.001f});
    float most = 0.0f;
    for (float s : sound) most = std::max(most, std::abs(limiter.Next({s, 0.25f * s})[1]));
    EXPECT_LE(most, 0.25f * (1.0f + 1e-6f)) << name;
  }
}

// How far over a finer meter than streaming services use may find it. Noise goes
// right up to half the sample rate, where no two meters agree. Music doesn't.
float Slack(const std::string& name) { return name == "noise" ? 0.25f : 0.05f; }

TEST(LimiterTest, NoTruePeakGoesOverTheCeiling) {
  for (const auto& [name, sound] : Loud())
    for (const bool automatic : {false, true}) {
      auto settings = kPulledDown;
      settings.automatic = automatic;
      settings.release_s = 0.001f;
      EXPECT_LE(Db(TruePeak(Limit(settings, sound))), -1.0f + Slack(name)) << name;
    }
}

TEST(LimiterTest, TheMeterInTheseTestsSeesBetweenSamples) {
  const auto sound = Sine(kRate / 4.0f, 1.0f, 2000, 0.785398f);
  EXPECT_NEAR(Peak(sound), 0.7071f, 0.001f);
  EXPECT_GE(TruePeak(sound), 0.99f);
}

TEST(LimiterTest, TheCeilingHoldsAtEverySampleRate) {
  for (const float rate : {22050.0f, 44100.0f, 96000.0f, 192000.0f}) {
    EXPECT_LE(Peak(Limit(kPulledDown, Noise(6.0f, 6000), rate)), Gain(-1.0f)) << rate;
    EXPECT_LE(Db(TruePeak(Limit(kPulledDown, Noise(6.0f, 6000), rate))), -1.0f + Slack("noise"))
        << rate;
  }
}

TEST(LimiterTest, WhateverComesInStaysFiniteAndUnderTheCeiling) {
  constexpr float kInfinity = std::numeric_limits<float>::infinity();
  constexpr float kMost = std::numeric_limits<float>::max();
  auto limiter = Ready({.threshold_db = -30.0f, .ceiling_db = -1.0f});
  Sound in = Noise(1.0f, 4000);
  size_t at = 500;
  for (float s : {kInfinity, -kInfinity, std::nanf(""), kMost, -kMost, 1e20f, 1e-40f})
    in[at += 400] = s;
  for (float s : Limit(limiter, in)) {
    ASSERT_TRUE(std::isfinite(s));
    ASSERT_LE(std::abs(s), Gain(-1.0f));
  }
  // And it recovers.
  limiter.Follow({});
  Limit(limiter, Sound(10 * 48000, 0.0f));
  EXPECT_NEAR(Peak(Limit(limiter, Sine(500.0f, 0.5f, 4000))), 0.5f, 0.001f);
}

TEST(LimiterTest, BelowTheThresholdOnlyTheLevelChanges) {
  const auto in = Noise(0.9f * Gain(-18.0f), 4000);
  const auto out = Limit({.threshold_db = -12.0f, .ceiling_db = -1.0f}, in);
  for (size_t i = 0; i < in.size(); ++i) ASSERT_NEAR(out[i], in[i] * Gain(11.0f), 1e-6f) << i;
}

TEST(LimiterTest, AtRestItIsExact) {
  const auto in = Noise(0.4f, 4000);
  EXPECT_EQ(Limit(LimiterSettings{}, in), in);
}

TEST(LimiterTest, OnceItHasLetGoItIsExactAgain) {
  auto limiter = Ready({.automatic = false, .release_s = 0.01f});
  Limit(limiter, Sine(500.0f, 4.0f, 4800));
  Limit(limiter, Sound(9600, 0.0f));
  const auto in = Noise(0.4f, 4000);
  EXPECT_EQ(Limit(limiter, in), in);
}

TEST(LimiterTest, ASoundComesOutWhenItSays) {
  for (const float rate : {44100.0f, 48000.0f, 192000.0f}) {
    auto limiter = Ready({}, rate);
    int late = 0;
    float out = limiter.Next({0.5f, 0.5f})[0];
    for (; out == 0.0f && late < 10000; ++late) out = limiter.Next({})[0];
    EXPECT_EQ(late, limiter.latency()) << rate;
    EXPECT_EQ(out, 0.5f);
    // Two milliseconds to see ahead, and less than one to look between samples.
    EXPECT_GE(static_cast<float>(late), 0.002f * rate);
    EXPECT_LE(static_cast<float>(late), 0.003f * rate);
  }
}

TEST(LimiterTest, TurnsDownBothSidesAlike) {
  auto limiter = Ready(kPulledDown);
  const auto loud = Noise(6.0f, 4000);
  const auto quiet = Sine(300.0f, 0.5f, 4000);
  for (size_t i = 0; i < loud.size(); ++i) {
    const auto [left, right] = limiter.Next({loud[i], quiet[i]});
    const auto late = static_cast<size_t>(limiter.latency());
    if (i < late || std::abs(loud[i - late]) < 0.1f) continue;
    ASSERT_NEAR(right, left / loud[i - late] * quiet[i - late], 1e-5f) << i;
  }
}

TEST(LimiterTest, EitherSideCanSetItOff) {
  for (const size_t side : {0u, 1u}) {
    auto limiter = Ready({});
    for (int i = 0; i < 1000; ++i) {
      Limiter::Frame in{};
      in[side] = 4.0f;
      limiter.Next(in);
    }
    EXPECT_NEAR(Reduction(limiter), Db(4.0f), 0.5f) << side;
  }
}

TEST(LimiterTest, SaysHowMuchItTurnsDown) {
  auto held = Ready({.threshold_db = -12.0f, .ceiling_db = -3.0f});
  for (float s : Sine(1000.0f, Gain(-6.0f), 48000)) held.Next({s, s});
  EXPECT_NEAR(Reduction(held), 6.0f, 0.2f);
  auto quiet = Ready({.threshold_db = -12.0f, .ceiling_db = -3.0f});
  for (float s : Sine(1000.0f, Gain(-13.0f), 4800)) quiet.Next({s, s});
  EXPECT_EQ(Reduction(quiet), 0.0f);
}

// How long until the reduction after `loud` is a tenth of what it was, in seconds.
float Recovery(const LimiterSettings& settings, const Sound& loud) {
  auto limiter = Ready(settings);
  for (float s : loud) limiter.Next({s, s});
  float most = 0.0f;
  for (int i = 0; i < limiter.latency(); ++i) {
    limiter.Next({});
    most = std::max(most, Reduction(limiter));
  }
  int samples = 0;
  for (; Reduction(limiter) > most / 10.0f && samples < 10 * 48000; ++samples) limiter.Next({});
  return static_cast<float>(samples) / kRate;
}

TEST(LimiterTest, ReleaseIsHowLongItTakesToLetGo) {
  for (const float release : {0.01f, 0.1f, 1.0f})
    EXPECT_NEAR(Recovery({.automatic = false, .release_s = release}, Sound(4800, 4.0f)), release,
                0.003f + 0.02f * release);
}

TEST(LimiterTest, AutomaticReleaseIsFastAfterAHitAndSlowAfterAHeldNote) {
  Sound hit(4800, 0.0f);
  hit.back() = 4.0f;
  EXPECT_LT(Recovery({}, hit), 0.15f);
  EXPECT_GT(Recovery({}, Sine(41.0f, 4.0f, 48000)), 1.0f);
}

// Of a held note, next to the note itself.
float Distortion(const LimiterSettings& settings, float hz) {
  auto limiter = Ready(settings);
  Limit(limiter, Sine(hz, 2.0f, 48000));
  const auto note = Limit(limiter, Sine(hz, 2.0f, 48000));
  const Sound settled(note.end() - 24000, note.end());
  float power = 0.0f;
  for (int harmonic = 2; harmonic <= 20; ++harmonic)
    power += std::pow(Tone(settled, hz * static_cast<float>(harmonic), kRate), 2.0f);
  return std::sqrt(power) / Tone(settled, hz, kRate);
}

TEST(LimiterTest, AutomaticReleaseKeepsAHeldBassNoteClean) {
  for (const float hz : {32.0f, 42.0f, 64.0f, 110.0f}) {
    EXPECT_LT(Distortion({}, hz), 0.005f) << hz;
    // What it avoids.
    EXPECT_GT(Distortion({.automatic = false, .release_s = 0.01f}, hz), 0.02f) << hz;
  }
}

TEST(LimiterTest, MovingAKnobNeverClicks) {
  const float still = LargestStep(Limit({.threshold_db = -12.0f}, Sine(100.0f, 0.2f, 9600)));
  for (const auto& [from, to] : {std::pair<LimiterSettings, LimiterSettings>{
                                     {.threshold_db = 0.0f}, {.threshold_db = -12.0f}},
                                 {{.threshold_db = -12.0f}, {.threshold_db = 0.0f}},
                                 {{.threshold_db = -12.0f, .ceiling_db = -12.0f},
                                  {.threshold_db = -12.0f, .ceiling_db = 0.0f}}}) {
    auto limiter = Ready(from);
    const auto in = Sine(100.0f, 0.2f, 9600);
    Sound out;
    for (size_t i = 0; i < in.size(); ++i) {
      if (i == 4920) limiter.Follow(to);  // At the top of a wave.
      out.push_back(limiter.Next({in[i], in[i]})[0]);
    }
    EXPECT_LT(LargestStep(out), 1.6f * still);
  }
}

TEST(LimiterTest, ANewReleaseBendsTheGainWithoutAJump) {
  const LimiterSettings automatic{}, slow{.automatic = false, .release_s = 1.0f},
      fast{.automatic = false, .release_s = 0.001f};
  for (const auto& [from, to] : {std::pair{slow, fast},
                                 {fast, slow},
                                 {automatic, fast},
                                 {fast, automatic},
                                 {slow, automatic}}) {
    auto limiter = Ready(from);
    for (float s : Sine(100.0f, 4.0f, 9600)) limiter.Next({s, s});
    for (int i = 0; i < limiter.latency(); ++i) limiter.Next({});
    EXPECT_GT(Reduction(limiter), 1.0f);  // Letting go as the knob moves.
    limiter.Follow(to);
    for (float before = limiter.gain(), left = 9600; left > 0; --left) {
      limiter.Next({});
      ASSERT_LT(std::abs(limiter.gain() - before), 0.025f);
      before = limiter.gain();
    }
  }
}

TEST(LimiterTest, ResetForgetsTheSoundAndTheSettings) {
  auto limiter = Ready({});
  for (float s : Noise(6.0f, 4000)) limiter.Next({s, s});
  limiter.Reset();
  limiter.Follow(kPulledDown);
  const auto in = Noise(1.0f, 4000);
  auto fresh = Ready(kPulledDown);
  EXPECT_EQ(Limit(limiter, in), Limit(fresh, in));
}

// Hosts change the sample rate wherever the sound had got to.
TEST(LimiterTest, PreparingAgainStartsAfresh) {
  const auto in = Noise(1.0f, 2000);
  auto fresh = Ready(kPulledDown, 44100.0f);
  const auto expected = Limit(fresh, in);
  for (const int played : {1000, 1050, 1100, 1150, 1200, 1250}) {
    auto limiter = Ready(kPulledDown, 192000.0f);
    for (float s : Noise(6.0f, played)) limiter.Next({s, s});
    limiter.Prepare(44100.0f);
    EXPECT_EQ(Limit(limiter, in), expected) << played;
  }
}

}  // namespace
}  // namespace audio
