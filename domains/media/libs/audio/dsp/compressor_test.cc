#include "domains/media/libs/audio/dsp/compressor.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <random>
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

Sound Sine(size_t samples, float hz, float level, float rate = kRate) {
  Sound sound(samples);
  for (size_t i = 0; i < samples; ++i)
    sound[i] = level * static_cast<float>(
                           std::sin(2.0 * std::numbers::pi * hz * static_cast<double>(i) / rate));
  return sound;
}
Sound Noise(size_t samples, float level, unsigned seed = 1) {
  std::mt19937 random(seed);
  std::normal_distribution<float> normal(0.0f, level);
  Sound sound(samples);
  for (float& s : sound) s = normal(random);
  return sound;
}
Sound Last(const Sound& sound, size_t samples) {
  return {sound.end() - static_cast<std::ptrdiff_t>(samples), sound.end()};
}

CompressorLevels Play(Compressor& compressor, const CompressorSettings& settings, Sound& left,
                      Sound* right = nullptr, const Sound* side_left = nullptr,
                      const Sound* side_right = nullptr) {
  return compressor.Process(settings, left.data(), right == nullptr ? nullptr : right->data(),
                            side_left == nullptr ? nullptr : side_left->data(),
                            side_right == nullptr ? nullptr : side_right->data(),
                            static_cast<int>(left.size()));
}
Sound Compressed(Sound sound, const CompressorSettings& settings, const Sound* side = nullptr) {
  Compressor compressor;
  compressor.Prepare(kRate);
  Play(compressor, settings, sound, nullptr, side);
  return sound;
}

// By the book, so that the compressor's own curve isn't what it is held to: straight up
// to the knee, a parabola through it, and one part in `ratio` after.
float Expected(float in_db, float threshold, float ratio, float knee) {
  const float over = in_db - threshold;
  if (over <= -knee / 2.0f) return in_db;
  if (over >= knee / 2.0f) return threshold + over / ratio;
  const float into = over + knee / 2.0f;
  return in_db + (1.0f / ratio - 1.0f) * into * into / (2.0f * knee);
}

TEST(CompressorTest, SteadyTonesComeOutWhereTheRatioAndKneeSayAndTheMeterAgrees) {
  for (float rate : {44100.0f, 96000.0f})
    for (float hz : {40.0f, 1000.0f, 15000.0f})
      for (const auto& [ratio, knee] :
           {std::pair(1.5f, 0.0f), {4.0f, 0.0f}, {4.0f, 12.0f}, {20.0f, 24.0f}})
        for (float level : {-40.0f, -24.0f, -20.0f, -16.0f, -6.0f, 0.0f}) {
          const CompressorSettings settings{
              .threshold_db = -20.0f, .ratio = ratio, .knee_db = knee, .release_s = 0.05f};
          Compressor compressor;
          compressor.Prepare(rate);
          const auto half = static_cast<size_t>(rate / 2.0f);
          Sound tone = Sine(2 * half, hz, Gain(level), rate);
          compressor.Process(settings, tone.data(), nullptr, nullptr, nullptr,
                             static_cast<int>(half));
          const auto levels = compressor.Process(settings, tone.data() + half, nullptr, nullptr,
                                                 nullptr, static_cast<int>(half));
          const float expected = Expected(level, -20.0f, ratio, knee);
          const float out = Db(Tone(Last(tone, half), hz, rate));
          EXPECT_NEAR(out, expected, 0.05f)
              << hz << " Hz at " << level << " dB, " << ratio << ":1, knee " << knee;
          EXPECT_NEAR(levels.reduction_db, level - expected, 0.05f) << level;
          EXPECT_NEAR(Db(levels.heard), level, 0.05f) << level;
          EXPECT_NEAR(level - Compressor::ReductionAt(level, settings), expected, 0.01f) << level;
        }
}

// How far down it is `after` seconds after the tone's level changes.
float ReductionAfter(float before_db, float after_db, float after,
                     const CompressorSettings& settings, float rate) {
  Compressor compressor;
  compressor.Prepare(rate);
  const auto change = static_cast<size_t>(rate);
  Sound tone = Sine(change + static_cast<size_t>(after * rate) + 1, 1000.0f, 1.0f, rate);
  for (size_t i = 0; i < tone.size(); ++i) tone[i] *= Gain(i < change ? before_db : after_db);
  compressor.Process(settings, tone.data(), nullptr, nullptr, nullptr,
                     static_cast<int>(tone.size() - 1));
  return compressor.Process(settings, &tone.back(), nullptr, nullptr, nullptr, 1).reduction_db;
}

TEST(CompressorTest, AttackAndReleaseTakeTheTimeTheySay) {
  const float whole = 15.0f;  // 20 dB over, at 4:1.
  for (float rate : {44100.0f, 48000.0f, 192000.0f}) {
    for (float attack : {0.001f, 0.003f, 0.03f, 0.2f}) {
      const CompressorSettings settings{
          .threshold_db = -20.0f, .ratio = 4.0f, .knee_db = 0.0f, .attack_s = attack};
      EXPECT_NEAR(ReductionAfter(-60.0f, 0.0f, attack, settings, rate) / whole,
                  1.0f - std::exp(-1.0f), attack < 0.002f ? 0.07f : 0.03f)
          << attack << " at " << rate;
    }
    for (float release : {0.005f, 0.02f, 0.1f, 1.0f}) {
      const CompressorSettings settings{
          .threshold_db = -20.0f, .ratio = 4.0f, .knee_db = 0.0f, .release_s = release};
      EXPECT_NEAR(ReductionAfter(0.0f, -60.0f, release, settings, rate) / whole, std::exp(-1.0f),
                  release < 0.01f ? 0.07f : 0.04f)
          << release << " at " << rate;
    }
  }
}

// The price of following the height of a low wave, and not each swing of it.
TEST(CompressorTest, AfterALowNoteStopsDeadItLetsGoLittleMoreThanAWaveOrThreeLate) {
  const CompressorSettings settings{
      .threshold_db = -40.0f, .ratio = 8.0f, .knee_db = 0.0f, .release_s = 0.005f};
  Compressor compressor;
  compressor.Prepare(kRate);
  Sound note = Sine(48000, 50.0f, 1.0f), gap(3120, 0.0f), sample(1, 0.0f);
  Play(compressor, settings, note);
  Play(compressor, settings, gap);  // 65 ms.
  EXPECT_LT(Play(compressor, settings, sample).reduction_db, 35.0f * std::exp(-1.0f));
}

// Each step of a long release at a high rate is tiny next to the reduction.
TEST(CompressorTest, ALongReleaseGetsAllTheWay) {
  Compressor compressor;
  compressor.Prepare(192000.0f);
  const CompressorSettings settings{
      .threshold_db = -40.0f, .ratio = 4.0f, .knee_db = 0.0f, .release_s = 2.0f};
  Sound loud = Sine(48000, 1000.0f, 1.0f, 192000.0f);
  Play(compressor, settings, loud);
  Sound quiet = Sine(192000 * 20, 1000.0f, Gain(-38.0f), 192000.0f);
  Play(compressor, settings, quiet);
  EXPECT_NEAR(Db(Peak(Last(quiet, 1920))), -39.5f, 0.02f);
}

TEST(CompressorTest, BothSidesAreTurnedDownTogether) {
  for (bool swapped : {false, true}) {
    Sound loud = Noise(9600, 0.5f), quiet = loud;
    for (float& s : quiet) s *= 0.125f;
    Compressor compressor;
    compressor.Prepare(kRate);
    const auto levels = swapped ? Play(compressor, {.threshold_db = -30.0f}, quiet, &loud)
                                : Play(compressor, {.threshold_db = -30.0f}, loud, &quiet);
    EXPECT_GT(levels.reduction_db, 10.0f);
    for (size_t i = 0; i < loud.size(); ++i) ASSERT_NEAR(loud[i], 8.0f * quiet[i], 1e-5f) << i;
  }
}

constexpr CompressorSettings kDucks{.threshold_db = -30.0f, .ratio = 10.0f, .external = true};

TEST(CompressorTest, ALoudSidechainTurnsDownAQuietTrackAndIsNotHeard) {
  const Sound track = Sine(48000, 200.0f, Gain(-40.0f)), side = Sine(48000, 1000.0f, 1.0f);
  // By itself, the track is under the threshold.
  EXPECT_EQ(Compressed(track, kDucks), track);
  const Sound out = Last(Compressed(track, kDucks, &side), 24000);
  EXPECT_NEAR(Db(Tone(out, 200.0f, kRate)), -67.0f, 0.1f);
  EXPECT_LT(Tone(out, 1000.0f, kRate) / Tone(out, 200.0f, kRate), 1e-4f);
  EXPECT_EQ(Peak(Compressed(Sound(48000), kDucks, &side)), 0.0f);
  // Even at the settings that let most through.
  EXPECT_EQ(
      Peak(Compressed(Sound(4800), {.makeup_db = 24.0f, .mix = 0.5f, .external = true}, &side)),
      0.0f);
}

TEST(CompressorTest, OnlyTheSidechainCountsWhileItListensToThat) {
  const Sound track = Noise(9600, 0.5f), silence(9600);
  EXPECT_EQ(Compressed(track, kDucks, &silence), track);
  auto itself = kDucks;
  itself.external = false;
  EXPECT_EQ(Compressed(track, itself, &silence), Compressed(track, itself));
  EXPECT_NE(Compressed(track, itself), track);
}

TEST(CompressorTest, WithNothingConnectedItListensToTheTrack) {
  const Sound track = Noise(9600, 0.5f);
  auto itself = kDucks;
  itself.external = false;
  EXPECT_EQ(Compressed(track, kDucks), Compressed(track, itself));
}

TEST(CompressorTest, AMonoOrStereoSidechainWorksOnAMonoOrStereoTrack) {
  const Sound loud = Sine(24000, 1000.0f, 1.0f), none(24000);
  for (bool stereo : {false, true})
    for (const auto& [side_left, side_right] :
         {std::pair<const Sound*, const Sound*>(&loud, nullptr), {&loud, &none}, {&none, &loud}}) {
      Sound left = Sine(24000, 200.0f, 0.01f), right = left;
      Compressor compressor;
      compressor.Prepare(kRate);
      Play(compressor, kDucks, left, stereo ? &right : nullptr, side_left, side_right);
      EXPECT_NEAR(Db(Peak(Last(left, 4800))), -67.0f, 0.1f);
      if (stereo) EXPECT_EQ(right, left);
    }
}

TEST(CompressorTest, AtOneToOneOrNoMixTheSoundIsUntouched) {
  const Sound track = Noise(9600, 0.7f);
  EXPECT_EQ(Compressed(track, {.threshold_db = -40.0f, .ratio = 1.0f}), track);
  EXPECT_EQ(Compressed(track, {.threshold_db = -40.0f, .makeup_db = 20.0f, .mix = 0.0f}), track);
  EXPECT_NE(Compressed(track, {.threshold_db = -40.0f}), track);
}

TEST(CompressorTest, TheMixIsOfWhatCameInAndWhatItMade) {
  const Sound track = Noise(9600, 0.5f);
  CompressorSettings settings{.threshold_db = -30.0f, .makeup_db = 9.0f};
  const Sound all = Compressed(track, settings);
  settings.mix = 0.25f;
  const Sound some = Compressed(track, settings);
  for (size_t i = 0; i < track.size(); ++i)
    ASSERT_NEAR(some[i], 0.75f * track[i] + 0.25f * all[i], 1e-5f) << i;
}

TEST(CompressorTest, MakeupRaisesWhatItMade) {
  const Sound track = Noise(9600, 0.5f);
  const Sound plain = Compressed(track, {.threshold_db = -30.0f});
  const Sound raised = Compressed(track, {.threshold_db = -30.0f, .makeup_db = 6.0f});
  for (size_t i = 0; i < track.size(); ++i) ASSERT_NEAR(raised[i], plain[i] * Gain(6.0f), 1e-5f);
}

TEST(CompressorTest, TheLowCutIsOnlyOnWhatItListensTo) {
  CompressorSettings settings{.threshold_db = -20.0f, .ratio = 4.0f};
  const Sound bass = Sine(48000, 40.0f, 1.0f);
  EXPECT_LT(Db(Peak(Last(Compressed(bass, settings), 4800))), -14.0f);
  settings.low_cut_hz = 200.0f;
  // 28 dB down at 40 Hz, so nothing is over the threshold, and the bass comes out whole.
  const Sound out = Compressed(bass, settings);
  for (size_t i = 43200; i < bass.size(); ++i) ASSERT_NEAR(out[i], bass[i], 1e-4f) << i;
  // What is well above it still counts in full.
  EXPECT_NEAR(Db(Peak(Last(Compressed(Sine(48000, 5000.0f, 1.0f), settings), 4800))), -15.0f, 0.1f);
}

// The most of any overtone, below the note.
float Distortion(const Sound& sound, float hz) {
  const Sound settled = Last(sound, 48000);
  float most = 0.0f;
  for (int i = 2; i <= 20; ++i)
    most = std::max(most, Tone(settled, hz * static_cast<float>(i), kRate));
  return Db(most / Tone(settled, hz, kRate));
}

TEST(CompressorTest, AHeldBassNoteStaysCleanHoweverQuickItIs) {
  for (float hz : {30.0f, 41.2f, 55.0f, 110.0f})
    for (float release : {0.005f, 0.05f, 0.5f}) {
      const Sound out = Compressed(
          Sine(96000, hz, 1.0f),
          {.threshold_db = -24.0f, .ratio = 8.0f, .attack_s = 0.0001f, .release_s = release});
      EXPECT_LT(Distortion(out, hz), -60.0f) << hz << " " << release;
    }
}

TEST(CompressorTest, TheBypassIsWhatCameInAtOnce) {
  const Sound track = Noise(9600, 0.7f);
  EXPECT_EQ(Compressed(track, {.threshold_db = -40.0f, .makeup_db = 12.0f, .bypassed = true}),
            track);
  Sound sound = track;
  Compressor compressor;
  compressor.Prepare(kRate);
  const auto levels = Play(compressor, {.threshold_db = -40.0f, .bypassed = true}, sound);
  EXPECT_EQ(levels.reduction_db, 0.0f);
  EXPECT_EQ(levels.out, Peak(track));
}

TEST(CompressorTest, ABypassSwitchedOnMidSongBecomesExact) {
  const Sound track = Noise(9600, 0.5f);
  Compressor compressor;
  compressor.Prepare(kRate);
  Sound sound = track;
  Play(compressor, {.threshold_db = -30.0f, .makeup_db = 12.0f}, sound);
  for (int i = 0; i < 2; ++i) {
    sound = track;
    Play(compressor, {.threshold_db = -30.0f, .makeup_db = 12.0f, .bypassed = true}, sound);
  }
  EXPECT_EQ(sound, track);
}

// What moves is a level, so a jump in it would be a click on a steady tone.
TEST(CompressorTest, NothingClicksWhenAControlMoves) {
  // At the top of a wave, where a jump shows. Between waves there is nothing to jump.
  constexpr int kMoves = 9720;
  // As quick as it goes, so that the attack hides nothing.
  const CompressorSettings quick{.threshold_db = -10.0f, .attack_s = 0.0001f, .release_s = 0.005f};
  const auto with = [&](auto change) {
    auto settings = quick;
    change(settings);
    return settings;
  };
  const Sound side = Sine(19200, 100.0f, 1.0f);
  for (const auto& other :
       {with([](auto& s) { s.threshold_db = -50.0f; }), with([](auto& s) { s.ratio = 20.0f; }),
        with([](auto& s) { s.knee_db = 24.0f; }), with([](auto& s) { s.attack_s = 0.2f; }),
        with([](auto& s) { s.release_s = 2.0f; }), with([](auto& s) { s.low_cut_hz = 500.0f; }),
        with([](auto& s) { s.makeup_db = 24.0f; }), with([](auto& s) { s.mix = 0.0f; }),
        with([](auto& s) { s.external = true; }), with([](auto& s) { s.bypassed = true; })})
    for (const auto& [from, to] : {std::pair(quick, other), std::pair(other, quick)}) {
      Compressor compressor;
      compressor.Prepare(kRate);
      Sound tone = Sine(19200, 100.0f, 0.5f);
      compressor.Process(from, tone.data(), nullptr, side.data(), nullptr, kMoves);
      compressor.Process(to, tone.data() + kMoves, nullptr, side.data() + kMoves, nullptr,
                         19200 - kMoves);
      const float steady = std::max(LargestStep({tone.begin() + 4800, tone.begin() + 9600}),
                                    LargestStep({tone.begin() + 14400, tone.end()}));
      EXPECT_LT(LargestStep({tone.begin() + 9500, tone.begin() + 14400}), 1.5f * steady + 0.002f);
    }
}

TEST(CompressorTest, ABrokenSampleIsGotOverWhicheverWayItCameIn) {
  constexpr float kInfinity = std::numeric_limits<float>::infinity();
  const Sound track = Sine(96000, 200.0f, 0.5f), side = Sine(96000, 300.0f, 0.5f);
  const Sound fine = Compressed(track, kDucks, &side);
  for (float bad : {std::numeric_limits<float>::quiet_NaN(), kInfinity, -kInfinity, 1e38f}) {
    for (bool in_side : {false, true}) {
      Sound sound = track, key = side;
      (in_side ? key : sound)[1000] = bad;
      const Sound out = Compressed(sound, kDucks, &key);
      for (float s : out) ASSERT_TRUE(std::isfinite(s)) << bad;
      for (size_t i = 72000; i < out.size(); ++i) ASSERT_NEAR(out[i], fine[i], 1e-4f) << bad;
    }
  }
}

TEST(CompressorTest, TheMeterHasTheMostOfEach) {
  Compressor compressor;
  compressor.Prepare(kRate);
  Sound sound = Sine(24000, 1000.0f, 1.0f);
  std::fill(sound.begin() + 12000, sound.end(), 0.0f);
  const auto levels = Play(compressor,
                           {.threshold_db = -20.0f,
                            .ratio = 4.0f,
                            .knee_db = 0.0f,
                            .attack_s = 0.0001f,
                            .release_s = 0.01f},
                           sound);
  // Stopping dead is a small peak of its own.
  EXPECT_NEAR(Db(levels.heard), 0.7f, 0.8f);
  EXPECT_NEAR(levels.reduction_db, 15.5f, 0.6f);
  EXPECT_EQ(levels.out, Peak(sound));
}

TEST(CompressorTest, AfterAResetItStartsAtTheNewSettings) {
  const CompressorSettings before{.threshold_db = -40.0f, .makeup_db = 20.0f},
      after{.threshold_db = -10.0f, .ratio = 8.0f, .knee_db = 0.0f, .low_cut_hz = 100.0f};
  const Sound in = Noise(4000, 0.5f);
  Compressor compressor;
  compressor.Prepare(kRate);
  Sound out = in;
  Play(compressor, before, out);
  compressor.Reset();
  out = in;
  Play(compressor, after, out);
  EXPECT_EQ(out, Compressed(in, after));
}

TEST(CompressorTest, AResetForgetsALowCutThatIsNowOff) {
  const CompressorSettings before{.threshold_db = -40.0f, .low_cut_hz = 500.0f},
      off{.threshold_db = -40.0f}, on{.threshold_db = -40.0f, .low_cut_hz = 80.0f};
  const auto play = [&](Compressor& compressor) {
    Sound first = Sine(128, 60.0f, 0.5f), then = Sine(4000, 60.0f, 0.5f);
    Play(compressor, off, first);
    Play(compressor, on, then);
    return then;
  };
  Compressor used, fresh;
  used.Prepare(kRate);
  fresh.Prepare(kRate);
  Sound sound = Noise(4000, 0.5f);
  Play(used, before, sound);
  used.Reset();
  EXPECT_EQ(play(used), play(fresh));
}

TEST(CompressorTest, ASilentSidechainLeavesTheMakeup) {
  const CompressorSettings settings{.threshold_db = -40.0f, .makeup_db = 6.0f, .external = true};
  const Sound in = Sine(4000, 200.0f, 0.4f), silence(4000);
  EXPECT_NEAR(Db(Peak(Compressed(in, settings, &silence)) / Peak(in)), 6.0f, 0.01f);
}

TEST(CompressorTest, ItIsTheSameInAnyBlocks) {
  const Sound in = Noise(4000, 0.5f), side = Noise(4000, 0.5f, 2);
  const Sound whole = Compressed(in, kDucks, &side);
  Compressor compressor;
  compressor.Prepare(kRate);
  Sound out = in;
  for (size_t at = 0, size = 1; at < out.size(); at += size, size = size % 130 + 7)
    compressor.Process(kDucks, out.data() + at, nullptr, side.data() + at, nullptr,
                       static_cast<int>(std::min(size, out.size() - at)));
  EXPECT_EQ(out, whole);
}

}  // namespace
}  // namespace audio
