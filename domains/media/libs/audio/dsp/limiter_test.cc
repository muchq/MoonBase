#include "domains/media/libs/audio/dsp/limiter.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
#include <map>
#include <numbers>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "domains/media/libs/audio/testing/signal.h"

namespace audio {
namespace {

using Sound = std::vector<float>;
using testing::LargestStep;
using testing::Peak;
using testing::Tone;

constexpr float kRate = 48000.0f;

float Gain(float db) { return std::pow(10.0f, db / 20.0f); }
float Db(float gain) { return 20.0f * std::log10(gain); }

Sound Make(size_t samples, const std::function<float(float)>& at_second, float rate = kRate) {
  Sound sound(samples);
  for (size_t i = 0; i < samples; ++i) sound[i] = at_second(static_cast<float>(i) / rate);
  return sound;
}
Sound Sine(size_t samples, float hz, float level, float rate = kRate) {
  Sound sound(samples);
  for (size_t i = 0; i < samples; ++i)
    sound[i] = level * static_cast<float>(
                           std::sin(2.0 * std::numbers::pi * hz * static_cast<double>(i) / rate));
  return sound;
}
Sound Noise(size_t samples, float level) {
  std::mt19937 random(1);
  std::normal_distribution<float> normal(0.0f, level);
  Sound sound(samples);
  for (float& s : sound) s = normal(random);
  return sound;
}

Sound Limited(Sound sound, const LimiterSettings& settings, float rate = kRate) {
  Limiter limiter;
  limiter.Prepare(rate);
  limiter.Process(settings, sound.data(), nullptr, static_cast<int>(sound.size()));
  return sound;
}

// A windowed sinc that passes up to `cut` of the sample rate, `at` samples from
// its middle.
double Sinc(double at, double cut, int half) {
  if (std::abs(at) >= half) return 0.0;
  const double x = 2.0 * std::numbers::pi * cut * at;
  const double window = 0.42 + 0.5 * std::cos(std::numbers::pi * at / half) +
                        0.08 * std::cos(2.0 * std::numbers::pi * at / half);
  return 2.0 * cut * window * (x == 0.0 ? 1.0 : std::sin(x) / x);
}

// The highest the wave goes between samples, as finely and with as long a filter as
// this can afford. Shares nothing with the limiter's own.
float TruePeak(const Sound& sound, int steps = 20, int half = 64) {
  double peak = 0.0;
  for (int step = 0; step < steps; ++step) {
    std::vector<double> filter;
    for (int i = -half; i < half; ++i)
      filter.push_back(Sinc(i + static_cast<double>(step) / steps, 0.5, half));
    const double* const weights = filter.data();
    for (size_t n = 0; n + filter.size() <= sound.size(); ++n) {
      const float* const from = sound.data() + n;
      double sum = 0.0;
      for (int i = 0; i < 2 * half; ++i) sum += weights[i] * from[i];
      peak = std::max(peak, std::abs(sum));
    }
  }
  return static_cast<float>(peak);
}

// Without what is above `hz`, the top of what anyone hears.
Sound Below(const Sound& sound, float hz, float rate) {
  constexpr int kHalf = 150;
  Sound out(sound.size());
  for (int n = 0; n < static_cast<int>(sound.size()); ++n) {
    double sum = 0.0;
    for (int i = std::max(0, n - kHalf); i < std::min(static_cast<int>(sound.size()), n + kHalf);
         ++i)
      sum += Sinc(n - i, hz / rate, kHalf) * sound[static_cast<size_t>(i)];
    out[static_cast<size_t>(n)] = static_cast<float>(sum);
  }
  return out;
}

// What a mix might do, and worse.
std::map<std::string, Sound> Loud(float rate) {
  constexpr size_t kLong = 5000;
  std::map<std::string, Sound> sounds;
  sounds["noise"] = Noise(kLong, 3.0f);
  sounds["quiet noise"] = Noise(kLong, 0.4f);
  sounds["bass"] = Sine(kLong, 50.0f, 4.0f, rate);
  // All its samples miss the top of the wave by 3 dB.
  sounds["between samples"] = Make(kLong, [&](float s) {
    return 1.3f * std::sin(std::numbers::pi_v<float> * (std::round(s * rate) / 2.0f + 0.25f));
  });
  sounds["treble"] = Sine(kLong, 19000.0f, 4.0f, rate);
  sounds["bursts"] = Make(kLong, [&](float s) {
    return (static_cast<int>(s * 60.0f) % 2 != 0 ? 8.0f : 0.3f) * std::sin(s * 90000.0f);
  });
  sounds["square"] =
      Make(kLong, [](float s) { return static_cast<int>(s * 900.0f) % 2 != 0 ? 4.0f : -4.0f; });
  sounds["clicks"] =
      Make(kLong, [&](float s) { return static_cast<int>(s * rate) % 97 == 0 ? 50.0f : 0.0f; });
  for (auto& [name, sound] : sounds) sound = Below(sound, 20000.0f, rate);
  return sounds;
}

TEST(LimiterTest, NeitherASampleNorTheWaveBetweenGoesOverTheCeiling) {
  for (float rate : {44100.0f, 48000.0f, 96000.0f})
    for (const auto& [name, sound] : Loud(rate))
      for (const LimiterSettings& settings :
           {LimiterSettings{.threshold_db = -12.0f, .ceiling_db = -1.0f},
            LimiterSettings{.threshold_db = 0.0f, .ceiling_db = 0.0f, .automatic = false},
            LimiterSettings{.threshold_db = -24.0f,
                            .ceiling_db = -6.0f,
                            .release_s = 0.001f,
                            .automatic = false}}) {
        const Sound out = Limited(sound, settings, rate);
        EXPECT_LE(Db(Peak(out)), settings.ceiling_db) << name << " at " << rate;
        EXPECT_LE(Db(TruePeak(out)), settings.ceiling_db)
            << name << " at " << rate << " " << settings.release_s;
      }
}

// Near half the sample rate, a wave's height hangs on samples far from it.
TEST(LimiterTest, TheCeilingHoldsWithSoundRightUpToTheTop) {
  std::mt19937 random(1234);
  std::normal_distribution<float> normal;
  std::uniform_real_distribution<float> even(-2.0f, 2.0f);
  const std::map<std::string, std::function<float()>> kinds{
      {"normal", [&] { return normal(random); }},
      {"even", [&] { return even(random); }},
      {"signs", [&] { return even(random) < 0.0f ? -0.9f : 0.9f; }}};
  for (const auto& [kind, next] : kinds) {
    Sound sound(20000);
    for (float& s : sound) s = next();
    const Sound out = Limited(sound, {.ceiling_db = 0.0f});
    EXPECT_LE(Db(Peak(out)), 0.0f) << kind;
    EXPECT_LE(Db(TruePeak(out, 32, 256)), 0.0f) << kind;
  }
}

// Which must not cost what can be heard anything, even at the lowest usual rate.
TEST(LimiterTest, TrebleComesOutAtTheCeilingToo) {
  const Sound out = Limited(Sine(24000, 19000.0f, 2.0f, 44100.0f), {.ceiling_db = 0.0f}, 44100.0f);
  EXPECT_GT(Db(TruePeak({out.begin() + 12000, out.end()})), -0.3f);
}

TEST(LimiterTest, AClickUnderTheThresholdDucksNothing) {
  Sound left(9600), right = Sine(9600, 1000.0f, 0.1f);
  left[3000] = 0.9f;
  const Sound in = right;
  Limiter limiter;
  limiter.Prepare(kRate);
  const auto levels = limiter.Process({.ceiling_db = 0.0f}, left.data(), right.data(), 9600);
  EXPECT_EQ(levels.reduction_db, 0.0f);
  const auto late = static_cast<size_t>(limiter.latency());
  for (size_t i = late; i < right.size(); ++i) ASSERT_NEAR(right[i], in[i - late], 1e-6f) << i;
}

TEST(LimiterTest, TrebleUnderTheThresholdIsLeftAlone) {
  constexpr LimiterSettings kQuick{.ceiling_db = 0.0f, .release_s = 0.001f, .automatic = false};
  for (float rate : {44100.0f, 48000.0f}) {
    Sound tone = Sine(9600, 20000.0f, 0.9f, rate);
    Limiter limiter;
    limiter.Prepare(rate);
    // It starts too suddenly to stay under by itself.
    limiter.Process(kQuick, tone.data(), nullptr, 4800);
    const auto levels = limiter.Process(kQuick, tone.data() + 4800, nullptr, 4800);
    EXPECT_EQ(levels.reduction_db, 0.0f) << rate;
  }
}

// Its true peak is partly a guess, but never by more than this.
TEST(LimiterTest, ASteadyToneAtTheVeryTopDucksTheOtherSideByTwoDecibelsAtMost) {
  for (float hz : {23000.0f, 23700.0f, 23900.0f})
    for (const auto& [level_db, most_db] :
         {std::pair(-6.0f, 0.0f), std::pair(-2.1f, 0.0f), std::pair(0.0f, 2.1f)}) {
      Sound left = Sine(48000, hz, Gain(level_db)), right = Sine(48000, 1000.0f, 0.1f);
      for (size_t i = 0; i < 4800; ++i) left[i] *= static_cast<float>(i) / 4800.0f;
      Limiter limiter;
      limiter.Prepare(kRate);
      const auto levels = limiter.Process({.ceiling_db = 0.0f}, left.data(), right.data(), 48000);
      EXPECT_LE(levels.reduction_db, most_db) << hz << " Hz at " << level_db;
    }
}

TEST(LimiterTest, NothingGoesOverWhileTheThresholdMoves) {
  Sound sound = Below(Noise(12000, 1.0f), 20000.0f, kRate);
  Limiter limiter;
  limiter.Prepare(kRate);
  int moves = 0;
  for (int at = 0; at < 12000; at += 300)
    limiter.Process({.threshold_db = ++moves % 2 == 0 ? 0.0f : -30.0f}, sound.data() + at, nullptr,
                    300);
  EXPECT_LE(Db(Peak(sound)), -1.0f);
  EXPECT_LE(Db(TruePeak(sound)), -1.0f);
}

// Any faster would click.
TEST(LimiterTest, ALowerCeilingHoldsWithinThirtyMilliseconds) {
  Sound sound = Sine(9600, 1000.0f, 1.0f);
  Limiter limiter;
  limiter.Prepare(kRate);
  limiter.Process({.threshold_db = -12.0f, .ceiling_db = 0.0f}, sound.data(), nullptr, 4800);
  limiter.Process({.threshold_db = -12.0f, .ceiling_db = -12.0f}, sound.data() + 4800, nullptr,
                  4800);
  EXPECT_LE(Db(Peak({sound.begin() + 4800 + 1440, sound.end()})), -12.0f);
}

// So that the tests above can't pass by turning everything down, or by a deaf meter.
TEST(LimiterTest, ALoudToneComesOutAtTheCeiling) {
  EXPECT_NEAR(Db(Peak(Sine(4000, 1000.0f, 1.0f))), 0.0f, 0.01f);
  const auto between = Loud(kRate)["between samples"];
  EXPECT_GT(Db(TruePeak(between)) - Db(Peak(between)), 2.5f);
  for (float ceiling : {0.0f, -1.0f, -9.0f}) {
    const Sound out = Limited(Sine(24000, 1000.0f, 1.0f), {-10.0f, ceiling});
    EXPECT_GT(Db(TruePeak({out.begin() + 12000, out.end()})), ceiling - 0.2f);
  }
}

TEST(LimiterTest, NothingAtTheCeilingIsBeyondReachOfAHugeOrBrokenSample) {
  constexpr float kInfinity = std::numeric_limits<float>::infinity();
  for (float bad : {std::numeric_limits<float>::quiet_NaN(), kInfinity, -kInfinity, 1e38f, 1e6f}) {
    Sound sound = Sine(48000, 200.0f, 0.1f);
    const Sound fine = Limited(sound, {.release_s = 0.01f, .automatic = false});
    sound[1000] = bad;
    const Sound out = Limited(sound, {.release_s = 0.01f, .automatic = false});
    for (float s : out) ASSERT_TRUE(std::isfinite(s) && std::abs(s) <= Gain(-1.0f)) << bad;
    // And it gets over it.
    for (size_t i = 24000; i < out.size(); ++i) ASSERT_NEAR(out[i], fine[i], 1e-4f) << bad;
  }
}

TEST(LimiterTest, BelowTheThresholdOnlyTheLevelChanges) {
  const Sound in = Noise(9600, 0.05f);
  ASSERT_LT(Peak(in), Gain(-12.0f));
  Limiter limiter;
  limiter.Prepare(kRate);
  Sound out = in;
  const auto levels = limiter.Process({.threshold_db = -10.0f, .ceiling_db = -1.0f}, out.data(),
                                      nullptr, static_cast<int>(out.size()));
  EXPECT_EQ(levels.reduction_db, 0.0f);
  const auto late = static_cast<size_t>(limiter.latency());
  for (size_t i = late; i < out.size(); ++i)
    ASSERT_NEAR(out[i], in[i - late] * Gain(9.0f), 1e-6f) << i;
}

TEST(LimiterTest, TheSoundIsAsLateAsItSays) {
  for (float rate : {8000.0f, 44100.0f, 48000.0f, 192000.0f})
    for (bool bypassed : {false, true}) {
      Limiter limiter;
      limiter.Prepare(rate);
      EXPECT_GT(limiter.latency(), 0);
      EXPECT_LT(static_cast<float>(limiter.latency()) / rate, 0.005f);
      Sound click(2000);
      click[100] = 0.5f;
      limiter.Process({.bypassed = bypassed}, click.data(), nullptr, 2000);
      const auto top = std::max_element(click.begin(), click.end());
      EXPECT_EQ(top - click.begin(), 100 + limiter.latency()) << rate;
    }
}

TEST(LimiterTest, ItIsDownBeforeAPeakArrivesAndNotLongBefore) {
  Sound sound = Sine(9600, 3000.0f, 0.5f);
  const Sound steady = Limited(sound, {});
  for (size_t i = 4800; i < 4810; ++i) sound[i] *= 8.0f;
  const Sound out = Limited(sound, {});
  size_t first = 0;
  while (std::abs(out[first] - steady[first]) < 1e-4f) ++first;
  Limiter limiter;
  limiter.Prepare(kRate);
  const size_t peak = 4800 + static_cast<size_t>(limiter.latency());
  EXPECT_LT(first, peak);
  EXPECT_GE(first, peak - static_cast<size_t>(0.002f * kRate));
}

// How far down it is `after` seconds after a loud passage of `loud` seconds.
float ReductionAfter(float loud, float after, const LimiterSettings& settings) {
  Limiter limiter;
  limiter.Prepare(kRate);
  const auto play = [&](float seconds, float level) {
    Sound sound = Sine(static_cast<size_t>(seconds * kRate), 1000.0f, level);
    return limiter.Process(settings, sound.data(), nullptr, static_cast<int>(sound.size()));
  };
  play(loud, 4.0f);
  play(after, 0.01f);
  return play(0.001f, 0.01f).reduction_db;
}

TEST(LimiterTest, ReleaseTakesTheTimeItSays) {
  for (float release : {0.01f, 0.1f, 1.0f}) {
    const LimiterSettings settings{.release_s = release, .automatic = false};
    const float whole = ReductionAfter(0.2f, 0.0f, settings);
    EXPECT_NEAR(whole, 12.1f, 0.2f);
    // From once the peak and its look-ahead have gone by.
    EXPECT_NEAR(ReductionAfter(0.2f, release + 0.0015f, settings) / whole, std::exp(-1.0f), 0.05f)
        << release;
  }
}

// Each step of a long release at a high rate is tiny next to the reduction.
TEST(LimiterTest, ALongReleaseGetsAllTheWay) {
  Limiter limiter;
  limiter.Prepare(192000.0f);
  const LimiterSettings settings{.ceiling_db = 0.0f, .release_s = 1.0f, .automatic = false};
  Sound louder(20000, Gain(21.0f)), after(800000, Gain(20.0f));
  limiter.Process(settings, louder.data(), nullptr, static_cast<int>(louder.size()));
  limiter.Process(settings, after.data(), nullptr, static_cast<int>(after.size()));
  EXPECT_NEAR(Db(after.back()), -0.1f, 0.06f);
}

TEST(LimiterTest, AutomaticReleaseIsQuickAfterAPeakAndSlowAfterALoudPassage) {
  EXPECT_LT(ReductionAfter(0.002f, 0.2f, {}), 1.0f);
  EXPECT_GT(ReductionAfter(2.0f, 0.2f, {}), 6.0f);
  // It does let go.
  EXPECT_LT(ReductionAfter(2.0f, 8.0f, {}), 1.0f);
}

// The most of any overtone, below the note.
float Distortion(const Sound& sound, float hz) {
  const Sound settled(sound.end() - 48000, sound.end());
  float most = 0.0f;
  for (int i = 2; i <= 20; ++i)
    most = std::max(most, Tone(settled, hz * static_cast<float>(i), kRate));
  return Db(most / Tone(settled, hz, kRate));
}

TEST(LimiterTest, AutomaticReleaseLeavesAHeldBassNoteClean) {
  for (float hz : {40.0f, 55.0f, 80.0f}) {
    const Sound note = Sine(4 * 48000, hz, 1.0f);
    EXPECT_LT(Distortion(Limited(note, {.threshold_db = -9.0f}), hz), -60.0f) << hz;
    // Which a quick release by hand doesn't.
    const LimiterSettings quick{.threshold_db = -9.0f, .release_s = 0.01f, .automatic = false};
    EXPECT_GT(Distortion(Limited(note, quick), hz), -40.0f) << hz;
  }
}

TEST(LimiterTest, BothSidesAreTurnedDownTogether) {
  Sound left = Sine(9600, 500.0f, 2.0f), right = Sine(9600, 500.0f, 0.25f);
  Limiter limiter;
  limiter.Prepare(kRate);
  limiter.Process({}, left.data(), right.data(), 9600);
  EXPECT_LE(Peak(left), Gain(-1.0f));
  for (size_t i = 0; i < left.size(); ++i) ASSERT_NEAR(left[i], 8.0f * right[i], 1e-5f) << i;
  // And the other way round.
  limiter.Reset();
  left = Sine(9600, 500.0f, 0.25f), right = Sine(9600, 500.0f, 2.0f);
  limiter.Process({}, left.data(), right.data(), 9600);
  EXPECT_LE(Peak(right), Gain(-1.0f));
}

TEST(LimiterTest, TheBypassIsWhatCameInAndOnlyLater) {
  const Sound in = Noise(9600, 2.0f);
  Sound out = in;
  Limiter limiter;
  limiter.Prepare(kRate);
  const auto levels = limiter.Process({.threshold_db = -20.0f, .bypassed = true}, out.data(),
                                      nullptr, static_cast<int>(out.size()));
  EXPECT_EQ(levels.reduction_db, 0.0f);
  const auto late = static_cast<size_t>(limiter.latency());
  for (size_t i = late; i < out.size(); ++i) ASSERT_EQ(out[i], in[i - late]) << i;
}

TEST(LimiterTest, ABypassSwitchedOnMidSongBecomesExact) {
  const Sound in = Noise(24000, 0.5f);
  Sound out = in;
  Limiter limiter;
  limiter.Prepare(kRate);
  limiter.Process({.threshold_db = -20.0f}, out.data(), nullptr, 4800);
  limiter.Process({.threshold_db = -20.0f, .bypassed = true}, out.data() + 4800, nullptr, 19200);
  const auto late = static_cast<size_t>(limiter.latency());
  for (size_t i = 9600; i < out.size(); ++i) ASSERT_EQ(out[i], in[i - late]) << i;
}

TEST(LimiterTest, AfterAResetItStartsAtTheNewSettings) {
  const LimiterSettings before{.threshold_db = -20.0f},
      after{.threshold_db = -2.0f, .ceiling_db = -4.0f};
  const Sound in = Noise(2000, 0.1f);
  Limiter limiter;
  limiter.Prepare(kRate);
  Sound out = in;
  limiter.Process(before, out.data(), nullptr, 2000);
  limiter.Reset();
  out = in;
  limiter.Process(after, out.data(), nullptr, 2000);
  EXPECT_EQ(out, Limited(in, after));
}

// What moves is a level, so a jump in it would be a click on a steady tone.
TEST(LimiterTest, NothingClicksWhenAControlMoves) {
  const LimiterSettings before{.threshold_db = -3.0f, .ceiling_db = -1.0f};
  for (const LimiterSettings& after :
       {LimiterSettings{.threshold_db = -30.0f, .ceiling_db = -1.0f},
        LimiterSettings{.threshold_db = -3.0f, .ceiling_db = -12.0f},
        LimiterSettings{.threshold_db = -3.0f, .ceiling_db = -1.0f, .bypassed = true}})
    for (const auto& [from, to] : {std::pair(before, after), std::pair(after, before)}) {
      Limiter limiter;
      limiter.Prepare(kRate);
      Sound tone = Sine(19200, 100.0f, 0.5f);
      limiter.Process(from, tone.data(), nullptr, 9600);
      limiter.Process(to, tone.data() + 9600, nullptr, 9600);
      const float steady = std::max(LargestStep({tone.begin() + 200, tone.begin() + 9600}),
                                    LargestStep({tone.begin() + 14400, tone.end()}));
      EXPECT_LT(LargestStep({tone.begin() + 9500, tone.begin() + 14400}), 1.5f * steady + 0.002f);
    }
}

TEST(LimiterTest, TheMeterSaysWhatHappened) {
  Limiter limiter;
  limiter.Prepare(kRate);
  Sound tone = Sine(9600, 1000.0f, 1.0f);
  // Asks for 6 dB over the ceiling.
  const auto levels = limiter.Process({.threshold_db = -6.0f, .ceiling_db = -2.0f}, tone.data(),
                                      nullptr, static_cast<int>(tone.size()));
  EXPECT_NEAR(levels.reduction_db, 6.0f, 0.2f);
  EXPECT_NEAR(Db(levels.out), -2.0f, 0.2f);
  // The most of either, though the sound ends quietly.
  limiter.Reset();
  tone = Sine(9600, 1000.0f, 1.0f);
  std::fill(tone.begin() + 1000, tone.end(), 0.0f);
  const auto most = limiter.Process(
      {.threshold_db = -6.0f, .ceiling_db = -2.0f, .release_s = 0.01f, .automatic = false},
      tone.data(), nullptr, 9600);
  EXPECT_GT(most.reduction_db, 5.8f);
  EXPECT_GT(Db(most.out), -2.2f);
}

TEST(LimiterTest, ItIsTheSameInAnyBlocksAndAfterAReset) {
  const Sound in = Noise(4000, 2.0f);
  const Sound whole = Limited(in, {});
  Limiter limiter;
  limiter.Prepare(kRate);
  for (int pass = 0; pass < 2; ++pass) {
    Sound out = in;
    for (size_t at = 0, size = 1; at < out.size(); at += size, size = size % 130 + 7)
      limiter.Process({}, out.data() + at, nullptr,
                      static_cast<int>(std::min(size, out.size() - at)));
    EXPECT_EQ(out, whole) << pass;
    limiter.Reset();
  }
}

}  // namespace
}  // namespace audio
