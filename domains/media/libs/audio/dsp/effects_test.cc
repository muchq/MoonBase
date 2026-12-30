#include "domains/media/libs/audio/dsp/effects.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

#include "domains/media/libs/audio/dsp/smoothing.h"

namespace audio {
namespace {

constexpr int kRate = 48000;

const EffectsSettings kOff;
const EffectsSettings kDelayOn{.delay = {.time_s = 0.1f}};
const EffectsSettings kReverbOn{.reverb = {}};
const EffectsSettings kBothOn{.delay = {.time_s = 0.1f}, .reverb = {}};

struct Sides {
  std::vector<float> left, right;
  bool operator==(const Sides&) const = default;
};

Sides Sine(int samples, float level, float hz = 100.0f) {
  Sides out;
  for (int i = 0; i < samples; ++i) {
    const float at = 2.0f * std::numbers::pi_v<float> * hz * static_cast<float>(i % kRate) / kRate;
    out.left.push_back(level * std::sin(at));
    out.right.push_back(0.5f * level * std::sin(at));
  }
  return out;
}

Sides Silence(int samples) {
  const auto size = static_cast<size_t>(samples);
  return {std::vector<float>(size), std::vector<float>(size)};
}

float Peak(const Sides& sound) {
  float most = 0.0f;
  for (const auto* side : {&sound.left, &sound.right})
    for (const float each : *side) most = std::max(most, std::abs(each));
  return most;
}

// How far the wave bends from one sample to the next, which a click does sharply.
float Bend(const std::vector<float>& side) {
  float most = 0.0f;
  for (size_t i = 2; i < side.size(); ++i)
    most = std::max(most, std::abs(side[i] - 2.0f * side[i - 1] + side[i - 2]));
  return most;
}

class EffectsTest : public ::testing::Test {
 protected:
  EffectsTest() { effects.Prepare(kRate); }

  Sides Play(const EffectsSettings& settings, Sides sound, int block = 512) {
    const int samples = static_cast<int>(sound.left.size());
    for (int at = 0; at < samples; at += block)
      effects.Process(settings, sound.left.data() + at, sound.right.data() + at,
                      std::min(block, samples - at));
    return sound;
  }

  Effects effects;
};

TEST_F(EffectsTest, OffTheyLeaveEverySampleAlone) {
  const auto in = Sine(kRate, 0.99f);
  EXPECT_EQ(Play(kOff, in), in);
  for (const auto& on : {kDelayOn, kReverbOn, kBothOn}) {
    EXPECT_NE(Play(on, in), in);
    Play(kOff, in);  // The fade.
    EXPECT_EQ(Play(kOff, in), in);
  }
}

TEST_F(EffectsTest, TheDelayGoesIntoTheReverb) {
  const auto in = Sine(kRate / 2, 0.3f);
  Delay delay;
  Reverb reverb;
  delay.Prepare(kRate);
  reverb.Prepare(kRate);
  auto wanted = in;
  const int samples = static_cast<int>(in.left.size());
  delay.Process(kBothOn.delay, wanted.left.data(), wanted.right.data(), samples);
  reverb.Process(kBothOn.reverb, wanted.left.data(), wanted.right.data(), samples);
  EXPECT_EQ(Play(kBothOn, in), wanted);
}

TEST_F(EffectsTest, TurningOneOnOrOffNeverClicks) {
  const float level = 0.99f;  // Where the ceiling comes and goes too.
  const float knob = level * Approach(0.02f, 0.01f, kRate);  // As a knob starts to move.
  // At any place in the wave.
  for (int early = 0; early < 480; early += 60)
    for (const auto& on : {kDelayOn, kReverbOn, kBothOn}) {
      effects.Reset();
      auto in = Sine(kRate, level, 105.0f);  // Its first echo is upside down.
      int at = 0;
      const auto play = [&](const EffectsSettings& settings, int samples) {
        effects.Process(settings, in.left.data() + at, in.right.data() + at, samples);
        at += samples;
      };
      play(kOff, 4800 + early);
      play(on, 9600);
      play(kOff, 1200);  // Back on before it has faded.
      play(on, 9600);
      play(kOff, 14400);
      EXPECT_LT(Bend(in.left), knob) << early;
    }
}

TEST_F(EffectsTest, OnAgainTheyHaveForgotten) {
  Play(kBothOn, Sine(kRate, 0.9f));
  EXPECT_GT(Peak(Play(kBothOn, Silence(4800))), 0.01f);
  Play(kOff, Silence(kRate / 2));
  EXPECT_EQ(Peak(Play(kBothOn, Silence(kRate))), 0.0f);
}

TEST_F(EffectsTest, AResetSilencesThem) {
  Play(kBothOn, Sine(kRate, 0.9f));
  effects.Reset();
  EXPECT_EQ(Peak(Play(kBothOn, Silence(kRate))), 0.0f);
  effects.Reset();
  const auto in = Sine(4800, 0.9f);
  EXPECT_EQ(Play(kOff, in), in) << "There is nothing left to fade";
}

TEST_F(EffectsTest, NothingGoesOverFullScale) {
  for (const auto& on : {kDelayOn, kReverbOn, kBothOn})
    for (const float mix : {0.35f, 1.0f}) {
      EffectsSettings loud = on;
      loud.delay.time_s = 0.1f;  // In step with the note.
      loud.delay.feedback = 0.95f;
      loud.reverb.decay_s = 30.0f;
      loud.delay.mix = loud.reverb.mix = mix;
      effects.Reset();
      const float most = Peak(Play(loud, Sine(3 * kRate, 1.0f)));
      EXPECT_GT(most, 0.8f);
      EXPECT_LE(most, 1.0f);
      // On the way out, too.
      EXPECT_LE(Peak(Play(kOff, Sine(kRate, 1.0f))), 1.0f);
    }
}

TEST_F(EffectsTest, WhatIsALittleTooLoudIsBentInNotCutOff) {
  EffectsSettings settings = kDelayOn;
  settings.delay = {.time_s = 0.1f, .feedback = 0.0f, .mix = 0.35f};  // Adds up to 1.35.
  const float most = Peak(Play(settings, Sine(kRate, 1.0f)));
  EXPECT_GT(most, 0.9f);
  EXPECT_LT(most, 1.0f);
}

TEST_F(EffectsTest, BlocksOfAnySizeSoundTheSame) {
  const auto play = [&](int block) {
    effects.Reset();
    std::vector<Sides> all;
    for (const auto& settings : {kOff, kBothOn, kDelayOn, kReverbOn, kOff})
      all.push_back(Play(settings, Sine(kRate / 4, 0.9f), block));
    return all;
  };
  EXPECT_EQ(play(512), play(77));
}

TEST_F(EffectsTest, MonoIsPlayedToo) {
  EffectsSettings settings = kDelayOn;
  settings.delay.ping_pong = false;
  auto mono = Sine(kRate, 0.9f).left;
  const auto both = Play(settings, {mono, mono});
  effects.Reset();
  effects.Process(settings, mono.data(), nullptr, kRate);
  EXPECT_EQ(mono, both.left);
  EXPECT_NE(mono, Sine(kRate, 0.9f).left);
}

}  // namespace
}  // namespace audio
