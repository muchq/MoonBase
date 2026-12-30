#include "domains/media/libs/audio/dsp/reverb.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <random>
#include <utility>
#include <vector>

#include "domains/media/libs/audio/dsp/poles.h"
#include "domains/media/libs/audio/testing/signal.h"

namespace audio {
namespace {

using Sound = std::vector<float>;
using testing::Peak;
using testing::Tone;

constexpr float kRate = 48000.0f;
constexpr size_t kSecond = 48000;

// All tail, with nothing done to it that a test doesn't ask for.
constexpr ReverbSettings kPlain{.damping = 0.0f, .flutter = 0.0f, .mix = 1.0f};
ReverbSettings Plain(auto change) {
  ReverbSettings settings = kPlain;
  change(settings);
  return settings;
}

double Power(const Sound& sound, size_t from, size_t samples) {
  double sum = 0.0;
  for (size_t i = from; i < from + samples; ++i) sum += static_cast<double>(sound[i]) * sound[i];
  return sum / static_cast<double>(samples);
}
double Power(const Sound& sound) { return Power(sound, 0, sound.size()); }
double Db(double power) { return 10.0 * std::log10(std::max(power, 1e-30)); }

Sound Click(size_t samples) {
  Sound sound(samples);
  sound[0] = 1.0f;
  return sound;
}
Sound Noise(size_t samples, float level, unsigned seed = 1) {
  std::mt19937 random(seed);
  std::uniform_real_distribution<float> any(-level, level);
  Sound sound(samples);
  for (float& s : sound) s = any(random);
  return sound;
}
Sound Sine(size_t samples, float hz, float level) {
  Sound sound(samples);
  for (size_t i = 0; i < samples; ++i)
    sound[i] = level * static_cast<float>(
                           std::sin(2.0 * std::numbers::pi * hz * static_cast<double>(i) / kRate));
  return sound;
}
// A short noise, then silence.
Sound Burst(size_t samples) {
  Sound sound = Noise(samples, 0.5f);
  std::fill(sound.begin() + 2400, sound.end(), 0.0f);
  return sound;
}

struct Stereo {
  Sound left, right;
};
Reverb Ready(float rate = kRate) {
  Reverb reverb;
  reverb.Prepare(rate);
  return reverb;
}
void Play(Reverb& reverb, const ReverbSettings& settings, Stereo& sound) {
  reverb.Process(settings, sound.left.data(), sound.right.data(),
                 static_cast<int>(sound.left.size()));
}
Stereo Reverberate(const Sound& in, const ReverbSettings& settings, float rate = kRate) {
  Reverb reverb = Ready(rate);
  Stereo sound{in, in};
  Play(reverb, settings, sound);
  return sound;
}

// Around a pitch, an octave or so wide.
Sound Band(Sound sound, float hz, float rate = kRate) {
  Poles once, twice;
  const float pitch = Poles::Pitch(hz, rate);
  for (float& s : sound) s = twice.Next(once.Next(s, pitch, 1.0f).band, pitch, 1.0f).band;
  return sound;
}

// Over a pitch, falling by 24 dB an octave.
Sound Above(Sound sound, float hz) {
  Poles once, twice;
  const float pitch = Poles::Pitch(hz, kRate);
  for (float& s : sound) s = twice.Next(once.Next(s, pitch, 1.4f).high, pitch, 1.4f).high;
  return sound;
}

// How long a tail takes to fall by 60 dB, from the straight line through what is left at each
// moment, between 5 and 35 dB down.
double SixtyDown(const Sound& tail, float rate = kRate) {
  std::vector<double> left(tail.size() + 1);
  for (size_t i = tail.size(); i-- > 0;)
    left[i] = left[i + 1] + static_cast<double>(tail[i]) * tail[i];
  const auto reaches = [&](double db) {
    const double level = left[0] * std::pow(10.0, db / 10.0);
    return static_cast<double>(std::ranges::find_if(left, [&](double l) { return l < level; }) -
                               left.begin());
  };
  return 2.0 * (reaches(-35.0) - reaches(-5.0)) / rate;
}
size_t Samples(float seconds, float rate = kRate) { return static_cast<size_t>(seconds * rate); }

TEST(ReverbTest, TheTailIsSixtyDownWhenDecaySays) {
  for (float rate : {44100.0f, 48000.0f, 96000.0f})
    for (float size : {3.0f, 12.0f, 40.0f})
      for (float decay : {0.5f, 2.0f, 8.0f}) {
        const auto out =
            Reverberate(Click(Samples(1.2f * decay, rate)),
                        Plain([&](auto& s) { s.size_m = size, s.decay_s = decay; }), rate);
        EXPECT_NEAR(SixtyDown(out.left, rate) / decay, 1.0, 0.1) << size << " m at " << rate;
        EXPECT_NEAR(SixtyDown(out.right, rate) / decay, 1.0, 0.1) << size << " m at " << rate;
      }
}

TEST(ReverbTest, TheTailLastsAsLongAtAnyPitch) {
  const auto out = Reverberate(Click(3 * kSecond), Plain([](auto& s) { s.decay_s = 2.0f; }));
  for (float hz : {125.0f, 500.0f, 2000.0f, 8000.0f})
    EXPECT_NEAR(SixtyDown(Band(out.left, hz)), 2.0, 0.3) << hz;
}

TEST(ReverbTest, DampingTakesTheHighsSoonerAndLeavesTheLows) {
  const auto lasts = [](float damping, float hz) {
    const auto out = Reverberate(Click(3 * kSecond),
                                 Plain([&](auto& s) { s.decay_s = 2.0f, s.damping = damping; }));
    return SixtyDown(Band(out.left, hz));
  };
  EXPECT_NEAR(lasts(1.0f, 125.0f), 2.0, 0.3);
  EXPECT_LT(lasts(0.5f, 8000.0f), 1.4);
  EXPECT_LT(lasts(1.0f, 8000.0f), 0.6);
}

// Walls that move are never on a whole sample for long, and what is between two of them is a
// little duller each time round.
TEST(ReverbTest, FlutterFadesTheHighestSooner) {
  const auto lasts = [](float size, float hz) {
    const auto out =
        Reverberate(Click(4 * kSecond),
                    Plain([&](auto& s) { s.decay_s = 3.0f, s.size_m = size, s.flutter = 0.25f; }));
    return SixtyDown(Band(out.left, hz)) / 3.0;
  };
  for (float size : {3.0f, 12.0f, 40.0f})
    for (float hz : {125.0f, 500.0f, 2000.0f}) EXPECT_NEAR(lasts(size, hz), 1.0, 0.15) << hz;
  EXPECT_GT(lasts(12.0f, 8000.0f), 0.7);
  EXPECT_GT(lasts(3.0f, 8000.0f), 0.4);
}

TEST(ReverbTest, SettingsSoundTheSameHoweverTheyWereReached) {
  for (float rate : {48000.0f, 192000.0f})
    for (float from : {Reverb::kSmallest, Reverb::kLargest}) {
      const auto to = Plain([](auto& s) { s.decay_s = 1.0f, s.pre_delay_s = 0.1f; });
      const auto silence = Samples(5.0f, rate);
      Reverb reverb = Ready(rate);
      Stereo sound{Sound(1), Sound(1)};
      Play(reverb, Plain([&](auto& s) { s.decay_s = 1.0f, s.size_m = from; }), sound);
      sound = {Sound(silence), Sound(silence)};
      Play(reverb, to, sound);
      const Sound click = Click(Samples(1.0f, rate));
      sound = {click, click};
      Play(reverb, to, sound);
      const Sound fresh = Reverberate(click, to, rate).left;
      double off = 0.0;
      for (size_t i = 0; i < fresh.size(); ++i) off += std::pow(sound.left[i] - fresh[i], 2.0);
      EXPECT_LT(Db(off / static_cast<double>(fresh.size()) / Power(fresh)), -40.0)
          << from << " m at " << rate;
    }
}

// Smooth noise has a kurtosis of 3, and separate echoes have far more.
TEST(ReverbTest, NoEchoStandsOut) {
  for (float size : {3.0f, 12.0f, 40.0f}) {
    const auto out = Reverberate(Click(2 * kSecond), Plain([&](auto& s) { s.size_m = size; }));
    constexpr size_t kPart = 960;
    for (size_t at = kPart; at + kPart < kSecond; at += kPart) {
      const double power = Power(out.left, at, kPart);
      double fourth = 0.0;
      for (size_t i = at; i < at + kPart; ++i) fourth += std::pow(out.left[i], 4.0);
      EXPECT_LT(fourth / kPart / (power * power), 6.0) << size << " m, " << at;
    }
  }
}

// A note that rings stands out of a spectrum. In noise, the strongest of this many is about 12 dB
// over the average.
TEST(ReverbTest, NoNoteRings) {
  for (float size : {3.0f, 12.0f, 40.0f})
    for (float flutter : {0.0f, 0.25f}) {
      if (size == 3.0f && flutter == 0.0f) continue;  // A closet with still walls does.
      const auto out = Reverberate(Click(3 * kSecond), Plain([&](auto& s) {
                                     s.size_m = size, s.decay_s = 3.0f, s.flutter = flutter;
                                   }));
      const Sound late(out.left.begin() + kSecond, out.left.begin() + kSecond + kSecond / 2);
      double most = 0.0, sum = 0.0;
      int count = 0;
      for (float hz = 200.0f; hz < 8000.0f; hz += 4.0f, ++count) {
        const double tone = Tone(late, hz, kRate);
        most = std::max(most, tone * tone);
        sum += tone * tone;
      }
      EXPECT_LT(Db(most / (sum / count)), 14.0) << size << " m, " << flutter;
    }
}

TEST(ReverbTest, TheLongestDecayNeverGrows) {
  for (float flight : {0.0f, 0.5f, 1.0f})
    for (float flutter : {0.0f, 1.0f})
      for (float size : {3.0f, 40.0f}) {
        const auto out = Reverberate(Burst(20 * kSecond), Plain([&](auto& s) {
                                       s.size_m = size, s.decay_s = Reverb::kLongest;
                                       s.flutter = flutter, s.flight = flight;
                                     }));
        // Which grains fly is chance, so it is only sure over a few seconds.
        const size_t apart = flight == 0.0f ? 1 : 3;
        for (size_t second = 1; second + apart < 20; ++second) {
          const double before = Power(out.left, second * kSecond, kSecond);
          if (before < 1e-12) break;
          EXPECT_LT(Power(out.left, (second + apart) * kSecond, kSecond), before)
              << second << " " << flight << " " << flutter << " " << size;
        }
      }
}

TEST(ReverbTest, NorDoesItWhileTheWallsMove) {
  for (float flight : {0.0f, 1.0f}) {
    Reverb reverb = Ready();
    Stereo sound{Burst(kSecond), Burst(kSecond)};
    auto settings = Plain([&](auto& s) { s.decay_s = Reverb::kLongest, s.flight = flight; });
    Play(reverb, settings, sound);
    const double before = Power(sound.left, kSecond / 2, kSecond / 2);
    double first = 0.0, last = 0.0;  // After moves the same way.
    for (int i = 0; i < 40; ++i) {
      settings.size_m = i % 2 == 0 ? Reverb::kLargest : Reverb::kSmallest;
      sound = {Sound(kSecond / 4), Sound(kSecond / 4)};
      Play(reverb, settings, sound);
      // It is as loud with less of it, so give that room.
      EXPECT_LT(Db(Power(sound.left) / before), 6.0) << i;
      if (i == 1) first = Power(sound.left);
      last = Power(sound.left);
    }
    // 9.5 seconds of 30 is 19 dB.
    EXPECT_LT(Db(last / first), -15.0) << flight;
  }
}

TEST(ReverbTest, HeldNotesStayInBounds) {
  for (float flight : {0.0f, 1.0f})
    for (float hz : {110.0f, 440.0f, 1000.0f}) {
      const auto out =
          Reverberate(Sine(20 * kSecond, hz, 0.5f),
                      Plain([&](auto& s) { s.decay_s = Reverb::kLongest, s.flight = flight; }));
      EXPECT_LT(Peak(out.left), 4.0f) << hz << " " << flight;
    }
}

TEST(ReverbTest, InMonoNothingCancels) {
  for (float width : {0.0f, 1.0f})
    for (float flight : {0.0f, 1.0f}) {
      const auto out = Reverberate(Click(2 * kSecond),
                                   Plain([&](auto& s) { s.width = width, s.flight = flight; }));
      Sound both(out.left.size());
      for (size_t i = 0; i < both.size(); ++i) both[i] = (out.left[i] + out.right[i]) / 2.0f;
      for (float hz : {125.0f, 500.0f, 2000.0f, 8000.0f}) {
        const double sides = (Power(Band(out.left, hz)) + Power(Band(out.right, hz))) / 2.0;
        // Sides with nothing in common lose 3 dB.
        EXPECT_GT(Db(Power(Band(both, hz)) / sides), -4.5) << hz << " " << width;
      }
    }
}

TEST(ReverbTest, WidthGoesFromOneSoundToTwo) {
  const auto alike = [](float width) {
    const auto out = Reverberate(Click(kSecond), Plain([&](auto& s) { s.width = width; }));
    double both = 0.0;
    for (size_t i = 0; i < kSecond; ++i) both += static_cast<double>(out.left[i]) * out.right[i];
    return both / kSecond / std::sqrt(Power(out.left) * Power(out.right));
  };
  EXPECT_NEAR(alike(0.0f), 1.0, 1e-6);
  EXPECT_NEAR(alike(1.0f), 0.0, 0.1);
  EXPECT_GT(alike(0.5f), 0.4);
}

TEST(ReverbTest, AHeldSoundIsAsLoudWhateverTheSizeAndDecay) {
  const Sound in = Noise(16 * kSecond, 0.3f);
  for (float size : {3.0f, 40.0f})
    for (float decay : {0.3f, 2.0f, 10.0f}) {
      const auto out = Reverberate(in, Plain([&](auto& s) { s.size_m = size, s.decay_s = decay; }));
      EXPECT_NEAR(Db(Power(out.left, 12 * kSecond, 4 * kSecond) / Power(in)), 0.0, 1.5)
          << size << " m, " << decay << " s";
    }
}

TEST(ReverbTest, BothSidesHearASoundOnOne) {
  Reverb reverb = Ready();
  Stereo sound{Click(kSecond), Sound(kSecond)};
  Play(reverb, kPlain, sound);
  EXPECT_NEAR(Db(Power(sound.left) / Power(sound.right)), 0.0, 1.5);
}

TEST(ReverbTest, TheTailStartsAfterThePreDelay) {
  for (float pre_delay : {0.0f, 0.1f, Reverb::kLongestPreDelay}) {
    const auto out =
        Reverberate(Click(kSecond), Plain([&](auto& s) { s.pre_delay_s = pre_delay; }));
    const auto first = static_cast<size_t>(
        std::ranges::find_if(out.left, [](float s) { return s != 0.0f; }) - out.left.begin());
    const size_t starts = Samples(pre_delay);
    EXPECT_GE(first, starts);
    EXPECT_LE(first, starts + Samples(0.01f));
  }
}

// An octave at a time, so a low note turns into higher ones and then into nothing.
TEST(ReverbTest, WhatFliesGoesUpAnOctave) {
  Sound in = Sine(4 * kSecond, 300.0f, 0.5f);
  std::fill(in.begin() + kSecond, in.end(), 0.0f);
  const auto tail = [&](float flight) {
    const auto out = Reverberate(in, Plain([&](auto& s) { s.decay_s = 6.0f, s.flight = flight; }));
    return Sound(out.left.begin() + kSecond, out.left.begin() + 2 * kSecond);
  };
  const auto share = [&](const Sound& sound, float hz) {
    return Db(Power(Band(sound, hz)) / Power(Band(sound, 300.0f)));
  };
  const Sound roosts = tail(0.0f), flies = tail(0.5f);
  EXPECT_LT(share(roosts, 1200.0f), -18.0);
  EXPECT_GT(share(flies, 600.0f), -6.0);
  EXPECT_GT(share(flies, 1200.0f), -9.0);
}

TEST(ReverbTest, TheMoreFliesTheSoonerTheNoteIsGoneAndNeverLater) {
  double last = std::numeric_limits<double>::infinity();
  for (float flight : {0.0f, 0.3f, 1.0f}) {
    const auto out = Reverberate(Click(8 * kSecond),
                                 Plain([&](auto& s) { s.decay_s = 6.0f, s.flight = flight; }));
    EXPECT_LT(SixtyDown(out.left), 6.6) << flight;
    const double low = SixtyDown(Band(out.left, 300.0f));
    EXPECT_LT(low, 0.9 * last) << flight;
    last = low;
  }
}

// Or a closet would empty at once and a cathedral hardly at all.
TEST(ReverbTest, ANoteFliesOffAsFastInASmallTower) {
  const auto lasts = [](float size) {
    const auto out =
        Reverberate(Click(8 * kSecond),
                    Plain([&](auto& s) { s.decay_s = 10.0f, s.flight = 1.0f, s.size_m = size; }));
    return SixtyDown(Band(out.left, 300.0f));
  };
  EXPECT_NEAR(lasts(3.0f) / lasts(18.0f), 1.0, 0.35);
}

TEST(ReverbTest, AShortTailIsNoLongerForFlying) {
  for (float size : {3.0f, 40.0f}) {
    const auto out =
        Reverberate(Click(kSecond),
                    Plain([&](auto& s) { s.decay_s = 0.3f, s.flight = 1.0f, s.size_m = size; }));
    EXPECT_LT(SixtyDown(out.left), 0.33) << size;
  }
}

// An octave over 18 kHz there is nothing, and at 48 kHz what tries comes back down to 12.
TEST(ReverbTest, WhatFliesTooHighIsGone) {
  const auto out =
      Reverberate(Sine(2 * kSecond, 18000.0f, 0.5f), Plain([](auto& s) { s.flight = 1.0f; }));
  const Sound late(out.left.begin() + kSecond, out.left.end());
  EXPECT_LT(Tone(late, 12000.0f, kRate) / Tone(late, 18000.0f, kRate), 0.04f);
}

TEST(ReverbTest, AMoveBendsTheTailByAThirdOfAnOctaveAtMost) {
  Reverb reverb = Ready();
  auto settings =
      Plain([](auto& s) { s.pre_delay_s = Reverb::kLongestPreDelay, s.decay_s = 0.3f; });
  Stereo sound{Sine(kSecond, 1000.0f, 0.5f), Sine(kSecond, 1000.0f, 0.5f)};
  Play(reverb, settings, sound);
  settings.pre_delay_s = 0.0f;
  sound = {Sine(kSecond, 1000.0f, 0.5f), Sine(kSecond, 1000.0f, 0.5f)};
  Play(reverb, settings, sound);
  EXPECT_LT(Db(Power(Above(sound.left, 3000.0f)) / Power(sound.left)), -30.0);
}

TEST(ReverbTest, FlutterMovesATailThatIsOtherwiseStill) {
  // How much of a held note has wandered an eighth of a hertz or more off its pitch.
  const auto strays = [](float flutter) {
    const Sound in = Sine(20 * kSecond, 1000.0f, 0.5f);
    const auto out = Reverberate(in, Plain([&](auto& s) { s.flutter = flutter; }));
    const Sound late(out.left.begin() + 4 * kSecond, out.left.end());
    const double tone = Tone(late, 1000.0f, kRate);
    return 1.0 - std::min(1.0, tone * tone / 2.0 / Power(late));
  };
  EXPECT_LT(strays(0.0f), 0.01);
  EXPECT_GT(strays(0.25f), 0.05);
  EXPECT_GT(strays(1.0f), strays(0.25f));
}

TEST(ReverbTest, LowCutThinsTheTailAndNotTheSound) {
  const auto level = [](float cut, float mix, float hz) {
    const auto out = Reverberate(Sine(3 * kSecond, hz, 0.5f),
                                 Plain([&](auto& s) { s.low_cut_hz = cut, s.mix = mix; }));
    return Db(Power(out.left, 2 * kSecond, kSecond));
  };
  EXPECT_NEAR(level(400.0f, 1.0f, 100.0f) - level(0.0f, 1.0f, 100.0f), -24.0, 1.0);
  EXPECT_NEAR(level(400.0f, 1.0f, 3000.0f) - level(0.0f, 1.0f, 3000.0f), 0.0, 0.2);
  EXPECT_NEAR(level(400.0f, 0.0f, 100.0f), Db(0.125), 0.01);
}

TEST(ReverbTest, MixGoesFromTheSoundToItsTail) {
  const Sound in = Noise(4800, 0.5f);
  EXPECT_EQ(Reverberate(in, Plain([](auto& s) { s.mix = 0.0f; })).left, in);
  EXPECT_EQ(Reverberate(in, Plain([](auto& s) { s.bypassed = true; })).left, in);
  const auto wet = Reverberate(in, kPlain),
             half = Reverberate(in, Plain([](auto& s) { s.mix = 0.5f; }));
  for (size_t i = 0; i < in.size(); ++i)
    ASSERT_NEAR(half.left[i], (in[i] + wet.left[i]) / 2.0f, 1e-6f);
}

// A step in a low note is a click. All of it is over 6 kHz, where the note has nothing.
TEST(ReverbTest, NoKnobClicks) {
  const auto from = Plain([](auto& s) { s.decay_s = 1.0f, s.mix = 0.5f; });
  const auto cut = Plain([](auto& s) { s.decay_s = 1.0f, s.mix = 0.5f, s.low_cut_hz = 60.0f; });
  const auto cuts = Plain([](auto& s) { s.decay_s = 1.0f, s.mix = 0.5f, s.low_cut_hz = 900.0f; });
  const std::vector<std::pair<const char*, ReverbSettings>> moves{
      {"size", Plain([](auto& s) { s.decay_s = 1.0f, s.mix = 0.5f, s.size_m = 40.0f; })},
      {"smaller", Plain([](auto& s) { s.decay_s = 1.0f, s.mix = 0.5f, s.size_m = 3.0f; })},
      {"decay", Plain([](auto& s) { s.decay_s = 30.0f, s.mix = 0.5f; })},
      {"pre-delay", Plain([](auto& s) { s.decay_s = 1.0f, s.mix = 0.5f, s.pre_delay_s = 0.2f; })},
      {"damping", Plain([](auto& s) { s.decay_s = 1.0f, s.mix = 0.5f, s.damping = 1.0f; })},
      {"flutter", Plain([](auto& s) { s.decay_s = 1.0f, s.mix = 0.5f, s.flutter = 1.0f; })},
      {"cut", cuts},
      {"width", Plain([](auto& s) { s.decay_s = 1.0f, s.mix = 0.5f, s.width = 0.0f; })},
      {"mix", Plain([](auto& s) { s.decay_s = 1.0f, s.mix = 1.0f; })},
      {"bypass", Plain([](auto& s) { s.decay_s = 1.0f, s.mix = 0.5f, s.bypassed = true; })}};
  const auto play = [](const ReverbSettings& from, const ReverbSettings& to) {
    Reverb reverb = Ready();
    const Sound tone = Sine(4 * kSecond, 150.0f, 0.5f);
    Sound out;
    for (size_t second = 0; second < 4; ++second) {
      const auto start = tone.begin() + static_cast<std::ptrdiff_t>(second * kSecond);
      const Sound part(start, start + kSecond);
      Stereo sound{part, part};
      Play(reverb, second % 2 == 1 ? to : from, sound);
      out.insert(out.end(), sound.left.begin(), sound.left.end());
    }
    const Sound rest = Above(out, 6000.0f);
    return Peak({rest.begin() + kSecond / 2, rest.end()});
  };
  for (const auto& [name, to] : moves) EXPECT_LT(play(from, to), 0.004f) << name;
  EXPECT_LT(play(cut, cuts), 0.004f) << "from one cut to another";
}

// What flies does reach that high, so this asks for less, and of a tail that is soon gone.
TEST(ReverbTest, NoGrainClicks) {
  const auto out =
      Reverberate(Sine(4 * kSecond, 60.0f, 0.5f),
                  Plain([](auto& s) { s.decay_s = 0.5f, s.flight = 1.0f, s.size_m = 40.0f; }));
  EXPECT_LT(Peak(Band(out.left, 12000.0f)), 0.003f);
}

TEST(ReverbTest, NorDoesTheKnobThatSendsThem) {
  Reverb reverb = Ready();
  for (int i = 0; i < 8; ++i) {
    const Sound part = Sine(kSecond / 2, 60.0f, 0.5f);
    Stereo sound{part, part};
    Play(reverb, Plain([&](auto& s) {
           s.decay_s = 0.5f, s.size_m = 40.0f, s.flight = i % 2 == 0 ? 0.0f : 1.0f;
         }),
         sound);
    const Sound high = Band(sound.left, 12000.0f);
    // The filter hears its own start.
    EXPECT_LT(Peak({high.begin() + 480, high.end()}), 0.003f) << i;
  }
}

TEST(ReverbTest, TheTailItReportsIsEighty) {
  for (float size : {3.0f, 40.0f})
    for (float decay : {0.3f, 3.0f})
      for (float flight : {0.0f, 1.0f}) {
        const auto settings = Plain([&](auto& s) {
          s.size_m = size, s.decay_s = decay, s.flight = flight, s.low_cut_hz = 21.0f;
          s.pre_delay_s = Reverb::kLongestPreDelay;
        });
        const auto tail = Samples(static_cast<float>(Reverb::Tail(settings)));
        Sound in = Noise(kSecond + tail + kSecond, 0.5f);
        std::fill(in.begin() + kSecond, in.end(), 0.0f);
        const auto out = Reverberate(in, settings);
        const double loud = Power(out.left, kSecond / 2, kSecond / 2);
        EXPECT_LT(Db(Power(out.left, kSecond + tail, 480) / loud), -80.0) << size << " " << decay;
      }
}

TEST(ReverbTest, TheTailItReportsIsEnoughWhateverCameBefore) {
  const auto at = [](float size, float decay, float pre_delay) {
    return Plain([&](auto& s) { s.size_m = size, s.decay_s = decay, s.pre_delay_s = pre_delay; });
  };
  const auto least = at(Reverb::kSmallest, Reverb::kShortest, 0.0f);
  for (const auto& [from, to] :
       {std::pair{at(Reverb::kLargest, Reverb::kLongest, Reverb::kLongestPreDelay), least},
        {at(Reverb::kSmallest, Reverb::kLongest, 0.0f), at(Reverb::kLargest, 6.0f, 0.25f)},
        {at(Reverb::kSmallest, Reverb::kLongest, 0.0f), at(Reverb::kLargest, 2.0f, 0.0f)}}) {
    Reverb reverb = Ready();
    Stereo sound{Noise(4 * kSecond, 0.5f), Noise(4 * kSecond, 0.5f, 2)};
    Play(reverb, from, sound);
    const double loud = Power(sound.left, 3 * kSecond, kSecond);
    const auto tail = Samples(static_cast<float>(Reverb::Tail(to)));
    sound = {Sound(tail + 4800), Sound(tail + 4800)};
    Play(reverb, to, sound);
    EXPECT_LT(Db(Power(sound.left, tail, 4800) / loud), -80.0) << to.size_m << " " << to.decay_s;
  }
  EXPECT_LT(Reverb::Tail(least), 2.0) << "And no longer than it needs";
  EXPECT_LT(Reverb::Tail(at(12.0f, 2.5f, 0.0f)), 6.0);
}

TEST(ReverbTest, DampingStopsAtAllOfIt) {
  const auto damped = [](float damping) {
    return Reverberate(Click(kSecond), Plain([&](auto& s) { s.damping = damping; })).left;
  };
  EXPECT_EQ(damped(1.2f), damped(1.0f));
  EXPECT_EQ(damped(-1.0f), damped(0.0f));
}

TEST(ReverbTest, AResetForgetsTheTailAndStartsTheSameAgain) {
  Reverb reverb = Ready();
  const auto settings = Plain(
      [](auto& s) { s.flutter = 1.0f, s.flight = 1.0f, s.damping = 0.5f, s.low_cut_hz = 200.0f; });
  Stereo first{Noise(kSecond, 0.5f), Noise(kSecond, 0.5f, 2)};
  Stereo second = first;
  Play(reverb, settings, first);
  reverb.Reset();
  Play(reverb, settings, second);
  EXPECT_EQ(first.left, second.left);
  EXPECT_EQ(first.right, second.right);
}

TEST(ReverbTest, OneBrokenSampleIsNotForever) {
  for (float broken :
       {std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN(), 1e30f}) {
    Sound in = Click(kSecond);
    in[100] = broken;
    const auto out = Reverberate(in, Plain([](auto& s) { s.flight = 1.0f, s.flutter = 1.0f; }));
    EXPECT_TRUE(std::ranges::all_of(out.left, [](float s) { return std::isfinite(s); }));
  }
}

}  // namespace
}  // namespace audio
