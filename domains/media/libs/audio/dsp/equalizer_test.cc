#include "domains/media/libs/audio/dsp/equalizer.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <limits>
#include <numbers>
#include <random>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "domains/media/libs/audio/testing/signal.h"

namespace audio {
namespace {

using Sound = std::vector<float>;
using testing::Peak;

constexpr float kRate = 48000.0f;
constexpr float kRates[] = {44100.0f, 48000.0f, 96000.0f, 192000.0f};
constexpr float kWidths[] = {0.1f, 0.5f, 1.0f, EqualizerBand::kSmooth, 4.0f};
constexpr FilterSlope kSlopes[] = {FilterSlope::k12, FilterSlope::k24, FilterSlope::k48};

float Gain(float db) { return std::pow(10.0f, db / 20.0f); }
float Db(double gain) { return static_cast<float>(20.0 * std::log10(gain)); }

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

EqualizerSettings Only(const EqualizerBand& band) {
  EqualizerSettings settings;
  settings.bands[1] = band;
  return settings;
}

// Every kind of band there is, at this frequency and width.
std::vector<EqualizerBand> Kinds(float hz, float octaves) {
  std::vector<EqualizerBand> bands;
  for (BandShape shape : {BandShape::kBell, BandShape::kLowShelf, BandShape::kHighShelf})
    for (float gain : {-18.0f, -6.0f, 6.0f, 18.0f})
      bands.push_back({.shape = shape, .hz = hz, .gain_db = gain, .octaves = octaves});
  for (BandShape shape : {BandShape::kLowCut, BandShape::kHighCut})
    for (FilterSlope slope : kSlopes)
      bands.push_back({.shape = shape, .slope = slope, .hz = hz, .octaves = octaves});
  return bands;
}

std::string Describe(const EqualizerBand& band, float rate) {
  return "shape " + std::to_string(static_cast<int>(band.shape)) + " slope " +
         std::to_string(static_cast<int>(band.slope)) + " at " + std::to_string(band.hz) + " Hz, " +
         std::to_string(band.gain_db) + " dB, " + std::to_string(band.octaves) + " octaves, " +
         std::to_string(rate);
}

void Play(Equalizer& equalizer, const EqualizerSettings& settings, Sound& sound, size_t from = 0,
          size_t to = std::string::npos) {
  equalizer.Process(settings, sound.data() + from, nullptr,
                    static_cast<int>(std::min(to, sound.size()) - from));
}
Sound Equalized(Sound sound, const EqualizerSettings& settings, float rate = kRate) {
  Equalizer equalizer;
  equalizer.Prepare(rate);
  Play(equalizer, settings, sound);
  return sound;
}

// The gain at `hz`, from what comes out after a click.
float Measured(const Sound& response, float hz, float rate) {
  std::complex<double> sum = 0.0;
  const auto step = std::polar(1.0, -2.0 * std::numbers::pi * hz / rate);
  std::complex<double> turn = 1.0;
  for (float s : response) {
    sum += static_cast<double>(s) * turn;
    turn *= step;
  }
  return Db(std::abs(sum));
}

// The textbook curve, which no filter made of samples follows all the way up.
float Textbook(const EqualizerBand& band, float hz) {
  const std::complex<double> s(0.0, hz / band.hz);
  const double q = 1.0 / (2.0 * std::sinh(std::numbers::ln2 / 2.0 * band.octaves));
  const double a = std::pow(10.0, band.gain_db / 40.0);
  if (band.shape == BandShape::kBell)
    return Db(std::abs((s * s + s * a / q + 1.0) / (s * s + s / (a * q) + 1.0)));
  const double bend = q * std::numbers::sqrt2;  // 1 without a bump.
  if (band.shape == BandShape::kLowShelf || band.shape == BandShape::kHighShelf) {
    const auto t = band.shape == BandShape::kLowShelf ? s : 1.0 / s;
    const double damping = std::sqrt(a) * std::numbers::sqrt2 / std::cbrt(bend);
    return Db(std::abs(a * (t * t + t * damping + a) / (a * t * t + t * damping + 1.0)));
  }
  const auto t = band.shape == BandShape::kLowCut ? 1.0 / s : s;
  const int pairs = 1 << static_cast<int>(band.slope);
  std::complex<double> all = 1.0;
  for (int i = 0; i < pairs; ++i) {
    // Butterworth's, with the sharpest of them bent.
    double damping = 2.0 * std::sin(std::numbers::pi * (2 * i + 1) / (4.0 * pairs));
    if (i == 0) damping /= bend;
    all /= t * t + damping * t + 1.0;
  }
  return Db(std::abs(all));
}

TEST(EqualizerTest, FlatBandsLeaveTheSoundUntouched) {
  const Sound in = Noise(4800, 0.5f);
  for (float hz : {20.0f, 1000.0f, 20000.0f})
    for (float octaves : kWidths) {
      EqualizerSettings settings;
      settings.bands = {{{.shape = BandShape::kLowShelf, .hz = hz, .octaves = octaves},
                         {.hz = hz, .octaves = octaves},
                         {.hz = hz, .octaves = octaves},
                         {.shape = BandShape::kHighShelf, .hz = hz, .octaves = octaves}}};
      EXPECT_EQ(Equalized(in, settings), in) << hz << " " << octaves;
      const EqualizerCurve curve(settings, kRate);
      EXPECT_EQ(curve.Db(StereoPart::kMid, hz), 0.0f);
    }
}

TEST(EqualizerTest, ABandThatIsOffDoesNothing) {
  const Sound in = Noise(4800, 0.5f);
  for (EqualizerBand band : Kinds(1000.0f, 0.5f)) {
    EXPECT_NE(Equalized(in, Only(band)), in);
    band.on = false;
    EXPECT_EQ(Equalized(in, Only(band)), in);
    EXPECT_EQ(EqualizerCurve(Only(band), kRate).Db(StereoPart::kMid, 1000.0f), 0.0f);
  }
}

TEST(EqualizerTest, TheCurveIsWhatTheFiltersDo) {
  for (float rate : kRates)
    for (float hz : {30.0f, 1000.0f, 9000.0f, 20000.0f})
      for (float octaves : {0.1f, 1.0f, 4.0f})
        for (const EqualizerBand& band : Kinds(hz, octaves)) {
          const double rung = std::min(Equalizer::Tail(Only(band), rate), 6.0);
          Sound click(static_cast<size_t>(rung * rate));
          click[0] = 1.0f;
          const Sound out = Equalized(click, Only(band), rate);
          const EqualizerCurve curve(Only(band), rate);
          for (float at : {25.0f, 200.0f, 1100.0f, 7000.0f, 15000.0f, 20000.0f, hz}) {
            // Far below that, what is left is rounding.
            if (curve.Db(StereoPart::kMid, at) > -70.0f)
              EXPECT_NEAR(Measured(out, at, rate), curve.Db(StereoPart::kMid, at), 0.05f)
                  << Describe(band, rate) << ", measured at " << at;
          }
        }
}

TEST(EqualizerTest, TheCurveOfAllIsTheBandsAddedUp) {
  EqualizerSettings settings;
  settings.bands = {{{.shape = BandShape::kLowCut, .hz = 80.0f},
                     {.hz = 300.0f, .gain_db = -9.0f},
                     {.hz = 3000.0f, .gain_db = 12.0f},
                     {.shape = BandShape::kHighShelf, .hz = 9000.0f, .gain_db = 4.0f}}};
  const EqualizerCurve curve(settings, kRate);
  Sound click(48000);
  click[0] = 1.0f;
  const Sound out = Equalized(click, settings);
  for (float hz : {40.0f, 300.0f, 1200.0f, 3000.0f, 16000.0f}) {
    float sum = 0.0f;
    for (size_t b = 0; b < EqualizerSettings::kBands; ++b) sum += curve.Db(b, hz);
    EXPECT_NEAR(curve.Db(StereoPart::kMid, hz), sum, 1e-3f);
    EXPECT_NEAR(Measured(out, hz, kRate), sum, 0.05f) << hz;
  }
}

// Plain bells and shelves are up to 13 dB out here, and cuts further.
// The README says these limits.
TEST(EqualizerTest, ItKeepsTheTextbookShapeUpToTheTop) {
  for (float rate : kRates)
    for (float hz : {20.0f, 100.0f, 1000.0f, 5000.0f, 8000.0f, 10000.0f, 12000.0f, 14000.0f,
                     16000.0f, 20000.0f})
      for (float octaves : kWidths)
        for (const EqualizerBand& band : Kinds(hz, octaves)) {
          const EqualizerCurve curve(Only(band), rate);
          const bool low = hz <= 5000.0f;
          const float allowed =
              // All there is to hear is gone by then.
              band.shape == BandShape::kLowCut && hz == 20000.0f ? 7.5f
              : rate > 90000.0f                                  ? (low ? 0.15f : 0.3f)
              : rate > 45000.0f                                  ? (low ? 1.15f : 2.2f)
                                                                 : (low ? 1.25f : 3.9f);
          float worst = 0.0f, where = 0.0f;
          for (float next = 20.0f; next < 20600.0f; next *= 1.03f) {
            const float at = std::min(next, 20000.0f);
            const float book = Textbook(band, at);
            const float off = std::abs(curve.Db(StereoPart::kMid, at) - book);
            if (book > -24.0f && off > worst) worst = off, where = at;
          }
          EXPECT_LT(worst, allowed) << Describe(band, rate) << ", worst at " << where;
        }
}

TEST(EqualizerTest, EachPointIsOnItsCurve) {
  for (float rate : kRates)
    for (float hz : {20.0f, 1000.0f, 20000.0f})
      for (float octaves : kWidths)
        for (const EqualizerBand& band : Kinds(hz, octaves)) {
          const float q = 1.0f / (2.0f * std::sinh(std::numbers::ln2_v<float> / 2.0f * octaves));
          const bool cut = band.shape == BandShape::kLowCut || band.shape == BandShape::kHighCut;
          const float height = cut                              ? Db(q)
                               : band.shape == BandShape::kBell ? band.gain_db
                                                                : band.gain_db / 2.0f;
          EXPECT_NEAR(EqualizerCurve(Only(band), rate).Db(1, hz), height, 0.02f)
              << Describe(band, rate);
        }
}

TEST(EqualizerTest, ABellIsAsWideAsItSays) {
  for (float octaves : {0.25f, 1.0f, 3.0f})
    for (float gain : {-12.0f, 12.0f}) {
      const EqualizerCurve curve(Only({.hz = 500.0f, .gain_db = gain, .octaves = octaves}), kRate);
      for (float side : {-0.5f, 0.5f})
        EXPECT_NEAR(curve.Db(StereoPart::kMid, 500.0f * std::exp2(side * octaves)), gain / 2.0f,
                    0.1f)
            << octaves;
    }
}

TEST(EqualizerTest, ACutFallsAtItsSlope) {
  constexpr float kFalls[] = {12.0f, 24.0f, 48.0f};
  for (size_t i = 0; i < std::size(kSlopes); ++i) {
    const EqualizerBand low{.shape = BandShape::kLowCut, .slope = kSlopes[i], .hz = 1000.0f};
    const EqualizerCurve under(Only(low), kRate);
    EXPECT_NEAR(under.Db(StereoPart::kMid, 200.0f) - under.Db(StereoPart::kMid, 100.0f), kFalls[i],
                0.5f);
    const EqualizerBand high{.shape = BandShape::kHighCut, .slope = kSlopes[i], .hz = 1000.0f};
    const EqualizerCurve over(Only(high), 192000.0f);
    EXPECT_NEAR(over.Db(StereoPart::kMid, 5000.0f) - over.Db(StereoPart::kMid, 10000.0f), kFalls[i],
                0.5f);
  }
}

TEST(EqualizerTest, ASmoothCutOrShelfHasNoBump) {
  for (float hz : {50.0f, 1000.0f, 9000.0f})
    for (const EqualizerBand& band : Kinds(hz, EqualizerBand::kSmooth)) {
      if (band.shape == BandShape::kBell) continue;
      const EqualizerCurve curve(Only(band), kRate);
      const float top = std::max(band.gain_db, 0.0f), bottom = std::min(band.gain_db, 0.0f);
      for (float at = 20.0f; at <= 20000.0f; at *= 1.05f) {
        EXPECT_LT(curve.Db(StereoPart::kMid, at), top + 0.1f) << Describe(band, kRate) << " " << at;
        if (band.shape == BandShape::kLowShelf || band.shape == BandShape::kHighShelf)
          EXPECT_GT(curve.Db(StereoPart::kMid, at), bottom - 0.1f)
              << Describe(band, kRate) << " " << at;
      }
    }
}

// What is not the tone in what comes out: a click is spread over everything. Where the
// curve moves the tone does too, but slowly, which the second difference hardly sees.
float Roughness(const Sound& sound) {
  float most = 0.0f;
  for (size_t i = 2; i < sound.size(); ++i)
    most = std::max(most, std::abs(sound[i] - 2.0f * sound[i - 1] + sound[i - 2]));
  return most;
}

TEST(EqualizerTest, NothingClicksWhenAnythingMoves) {
  std::vector<EqualizerSettings> places{{}};
  for (float hz : {60.0f, 2000.0f, 15000.0f})
    for (float octaves : {0.1f, 1.9f})
      for (EqualizerBand band : Kinds(hz, octaves)) places.push_back(Only(band));
  EqualizerSettings loud, off = Only({.hz = 90.0f, .gain_db = 18.0f}), bypassed = off;
  loud.output_db = 18.0f;
  bypassed.bypassed = true;
  off.bands[1].on = false;
  places.insert(places.end(), {loud, off, bypassed, Only({.hz = 90.0f, .gain_db = 18.0f})});
  const Sound in = Sine(28800, 100.0f, 0.1f);
  std::mt19937 random(3);
  for (const EqualizerSettings& from : places)
    for (int i = 0; i < 6; ++i) {
      const EqualizerSettings& to = places[random() % places.size()];
      Equalizer equalizer;
      equalizer.Prepare(kRate);
      Sound out = in;
      const size_t change = 14400 + 120 * (random() % 4);  // Quarters of a cycle.
      Play(equalizer, from, out, 0, change);
      Play(equalizer, to, out, change);
      const float steady = std::max(Roughness({out.begin() + 9600, out.begin() + 14400}),
                                    Roughness({out.begin() + 24000, out.end()}));
      // Changing at once is a jump of up to 1, and a ringing band that is moved a long way
      // whistles as it goes.
      EXPECT_LT(Roughness({out.begin() + 14390, out.end()}), 4.0f * steady + 0.007f)
          << Describe(from.bands[1], from.output_db) << " to "
          << Describe(to.bands[1], to.output_db);
    }
}

TEST(EqualizerTest, ANarrowBandCanSweepAtFullGainWhileItPlays) {
  for (float rate : {44100.0f, 192000.0f})
    for (int block : {1, 32, 1024}) {
      Equalizer equalizer;
      equalizer.Prepare(rate);
      Sound sound = Noise(static_cast<size_t>(2.0f * rate), 0.1f);
      const size_t size = sound.size();
      EqualizerSettings settings;
      for (size_t at = 0; at < size; at += static_cast<size_t>(block)) {
        // Up and down the whole range, ten times a second.
        const float turn = 10.0f * static_cast<float>(at) / rate;
        const float along = std::abs(2.0f * (turn - std::floor(turn)) - 1.0f);
        for (EqualizerBand& band : settings.bands)
          band = {.hz = 20.0f * std::pow(1000.0f, along), .gain_db = 18.0f, .octaves = 0.1f};
        Play(equalizer, settings, sound, at, at + static_cast<size_t>(block));
      }
      // All four on one note are 4,000 times as loud.
      EXPECT_LT(Peak(sound), 400.0f) << rate << " " << block;
      EXPECT_GT(Peak(sound), 0.3f);
    }
}

TEST(EqualizerTest, ItSettlesWhereItIsPut) {
  const Sound in = Noise(48000, 0.3f);
  Equalizer equalizer;
  equalizer.Prepare(kRate);
  Sound out = in;
  Play(equalizer, Only({.hz = 5000.0f, .gain_db = 12.0f}), out, 0, 4800);
  Play(equalizer, {}, out, 4800);
  EXPECT_NE(out[4900], in[4900]);
  for (size_t i = 14400; i < in.size(); ++i) ASSERT_EQ(out[i], in[i]) << "Flat, but not untouched";
}

TEST(EqualizerTest, ItArrivesWithinATenthOfASecond) {
  const EqualizerSettings to = Only({.hz = 1000.0f, .gain_db = 12.0f});
  Equalizer equalizer;
  equalizer.Prepare(kRate);
  Sound tone = Sine(24000, 1000.0f, 0.1f);
  Play(equalizer, Only({.hz = 100.0f}), tone, 0, 4800);
  Play(equalizer, to, tone, 4800);
  EXPECT_LT(Peak({tone.begin() + 4800, tone.begin() + 4848}), 0.12f);
  EXPECT_NEAR(Db(Peak({tone.begin() + 9600, tone.end()}) / 0.1), 12.0f, 0.1f);
}

TEST(EqualizerTest, OutputIsALevel) {
  const Sound in = Noise(1000, 0.1f);
  EqualizerSettings settings;
  settings.output_db = -6.0f;
  const Sound out = Equalized(in, settings);
  for (size_t i = 0; i < in.size(); ++i) ASSERT_NEAR(out[i], in[i] * Gain(-6.0f), 1e-6f);
}

TEST(EqualizerTest, TheSidesAreAlikeAndApart) {
  EqualizerSettings settings = Only({.hz = 700.0f, .gain_db = 9.0f});
  settings.bands[0] = {.shape = BandShape::kLowCut, .slope = FilterSlope::k48, .hz = 90.0f};
  const Sound in = Noise(4800, 0.2f);
  Sound left = in, right(4800);
  Equalizer equalizer;
  equalizer.Prepare(kRate);
  equalizer.Process(settings, left.data(), right.data(), 4800);
  EXPECT_EQ(left, Equalized(in, settings));
  EXPECT_EQ(Peak(right), 0.0f);
  equalizer.Reset();
  // And each comes out as it would by itself, to the last bit.
  left = in, right = Sine(4800, 777.0f, 0.4f);
  const Sound other = right;
  equalizer.Process(settings, left.data(), right.data(), 4800);
  EXPECT_EQ(left, Equalized(in, settings));
  EXPECT_EQ(right, Equalized(other, settings));
  equalizer.Reset();
  left.assign(4800, 0.0f), right = in;
  equalizer.Process(settings, left.data(), right.data(), 4800);
  EXPECT_EQ(right, Equalized(in, settings));
  EXPECT_EQ(Peak(left), 0.0f);
}

struct Pair {
  Sound left, right;
  bool operator==(const Pair&) const = default;
};
Pair Equalized(Pair sound, const EqualizerSettings& settings) {
  Equalizer equalizer;
  equalizer.Prepare(kRate);
  equalizer.Process(settings, sound.left.data(), sound.right.data(),
                    static_cast<int>(sound.left.size()));
  return sound;
}
EqualizerBand On(StereoPart part, EqualizerBand band) {
  band.on_mid = part == StereoPart::kMid;
  band.on_side = part == StereoPart::kSide;
  return band;
}
Pair Opposite(const Sound& left) {
  Sound right = left;
  for (float& s : right) s = -s;
  return {left, right};
}

TEST(EqualizerTest, ABandOnThePartThatIsntThereLeavesTheSoundUntouched) {
  const Sound noise = Noise(4800, 0.5f);
  const Pair middle{noise, noise}, sides = Opposite(noise);
  for (const EqualizerBand& band : Kinds(1000.0f, 0.5f)) {
    EXPECT_EQ(Equalized(middle, Only(On(StereoPart::kSide, band))), middle);
    EXPECT_EQ(Equalized(sides, Only(On(StereoPart::kMid, band))), sides);
    // And on its own part, it is the band that it is on both.
    EXPECT_EQ(Equalized(middle, Only(On(StereoPart::kMid, band))), Equalized(middle, Only(band)));
    EXPECT_EQ(Equalized(sides, Only(On(StereoPart::kSide, band))), Equalized(sides, Only(band)));
  }
}

TEST(EqualizerTest, ABandTakenOffAPartForgetsWhatItHeardThere) {
  const EqualizerBand band{.hz = 60.0f, .gain_db = 18.0f};
  const auto side = Only(On(StereoPart::kSide, band)), mid = Only(On(StereoPart::kMid, band));
  Equalizer equalizer;
  equalizer.Prepare(kRate);
  Pair loud = Opposite(Sine(24000, 60.0f, 0.5f));
  equalizer.Process(side, loud.left.data(), loud.right.data(), 24000);
  Pair silence{Sound(72000), Sound(72000)};
  equalizer.Process(mid, silence.left.data(), silence.right.data(), 72000);
  silence = {Sound(24000), Sound(24000)};
  equalizer.Process(side, silence.left.data(), silence.right.data(), 24000);
  EXPECT_EQ(Peak(silence.left), 0.0f);
}

TEST(EqualizerTest, MidAndSideAreEqualizedApart) {
  EqualizerSettings settings;
  settings.bands = {
      {On(StereoPart::kSide, {.shape = BandShape::kLowCut, .hz = 150.0f}),
       {.hz = 500.0f, .gain_db = -4.0f},
       On(StereoPart::kMid, {.hz = 2000.0f, .gain_db = 6.0f}),
       On(StereoPart::kSide, {.shape = BandShape::kHighShelf, .hz = 8000.0f, .gain_db = 9.0f})}};
  Sound click(48000);
  click[0] = 1.0f;
  const EqualizerCurve curve(settings, kRate);
  const Sound middle = Equalized(Pair{click, click}, settings).left;
  const Sound sides = Equalized(Opposite(click), settings).left;
  for (float hz : {60.0f, 150.0f, 500.0f, 2000.0f, 8000.0f, 16000.0f}) {
    EXPECT_NEAR(Measured(middle, hz, kRate), curve.Db(StereoPart::kMid, hz), 0.05f) << hz;
    EXPECT_NEAR(Measured(sides, hz, kRate), curve.Db(StereoPart::kSide, hz), 0.05f) << hz;
  }
  EXPECT_NEAR(curve.Db(StereoPart::kMid, 2000.0f) - curve.Db(StereoPart::kSide, 2000.0f), 6.0f,
              0.5f);
}

TEST(EqualizerTest, MonoIsAllMiddle) {
  const Sound in = Noise(4800, 0.3f);
  const EqualizerBand band{.hz = 800.0f, .gain_db = 9.0f};
  EXPECT_EQ(Equalized(in, Only(On(StereoPart::kMid, band))), Equalized(in, Only(band)));
  EXPECT_EQ(Equalized(in, Only(On(StereoPart::kSide, band))), in);
}

TEST(EqualizerTest, NothingClicksBetweenStereoMidAndSide) {
  Pair in{Sine(28800, 100.0f, 0.1f), Sine(28800, 100.0f, 0.03f)};
  for (const EqualizerBand& band : Kinds(90.0f, 1.0f)) {
    const EqualizerSettings places[] = {Only(band), Only(On(StereoPart::kMid, band)),
                                        Only(On(StereoPart::kSide, band))};
    for (const auto& from : places)
      for (const auto& to : places) {
        Equalizer equalizer;
        equalizer.Prepare(kRate);
        Pair out = in;
        // At a peak, and back again before it has arrived.
        int at = 0;
        for (const auto& [settings, until] :
             {std::pair{&from, 14520}, {&to, 14900}, {&from, 15300}, {&to, 28800}}) {
          equalizer.Process(*settings, out.left.data() + at, out.right.data() + at, until - at);
          at = until;
        }
        for (const Sound* side : {&out.left, &out.right}) {
          const float steady = std::max(Roughness({side->begin() + 9600, side->begin() + 14400}),
                                        Roughness({side->begin() + 24000, side->end()}));
          EXPECT_LT(Roughness({side->begin() + 14510, side->end()}), 4.0f * steady + 0.001f)
              << Describe(band, kRate);
        }
        // It has arrived, and is what it would have been from the start.
        const Pair straight = Equalized(in, to);
        for (size_t i = 27000; i < in.left.size(); ++i) {
          ASSERT_NEAR(out.left[i], straight.left[i], 1e-5f) << Describe(band, kRate);
          ASSERT_NEAR(out.right[i], straight.right[i], 1e-5f) << Describe(band, kRate);
        }
      }
  }
}

// How far the second band has moved, after each sample.
std::vector<float> Moves(const EqualizerSettings& settings, Sound sound, float rate = kRate) {
  Equalizer equalizer;
  equalizer.Prepare(rate);
  std::vector<float> moves;
  for (size_t i = 0; i < sound.size(); ++i) {
    Play(equalizer, settings, sound, i, i + 1);
    moves.push_back(equalizer.MovedDb(1));
  }
  return moves;
}

TEST(EqualizerTest, ABandMovesByItsRangeAndNoFurther) {
  for (BandShape shape : {BandShape::kBell, BandShape::kLowShelf, BandShape::kHighShelf})
    for (float range : {-12.0f, 9.0f})
      for (float gain : {0.0f, 3.0f}) {
        const float hz = 1000.0f;
        const EqualizerBand band{
            .shape = shape, .hz = hz, .gain_db = gain, .range_db = range, .threshold_db = -30.0f};
        const float far = band.SpanDb();
        // Well into a shelf, where all of it is heard.
        const float at = shape == BandShape::kLowShelf    ? 60.0f
                         : shape == BandShape::kHighShelf ? 9000.0f
                                                          : hz;
        const auto db = [&](float level_db) {
          const Sound in = Sine(48000, at, Gain(level_db));
          const Sound out = Equalized(in, Only(band));
          return Db(Peak({out.begin() + 24000, out.end()}) / Gain(level_db));
        };
        EXPECT_NEAR(db(-31.0f), gain, 0.1f) << Describe(band, kRate);
        // It sets off gently.
        EXPECT_NEAR(db(-30.0f + far / 4.0f), gain + 0.156f * range, 0.3f) << Describe(band, kRate);
        EXPECT_NEAR(db(-30.0f + far / 2.0f), gain + range / 2.0f, 0.3f) << Describe(band, kRate);
        for (float over : {1.0f, 12.0f, 18.0f})
          EXPECT_NEAR(db(-30.0f + far + over), gain + range, 0.1f) << Describe(band, kRate);
      }
}

TEST(EqualizerTest, ALoudSoundElsewhereDoesntMoveABand) {
  for (const auto& [shape, hz, loud] : {std::tuple{BandShape::kBell, 1000.0f, 60.0f},
                                        {BandShape::kBell, 1000.0f, 12000.0f},
                                        {BandShape::kLowShelf, 200.0f, 2000.0f},
                                        {BandShape::kHighShelf, 8000.0f, 800.0f}}) {
    const auto settings =
        Only({.shape = shape, .hz = hz, .range_db = -12.0f, .threshold_db = -30.0f});
    const auto moves = Moves(settings, Sine(9600, loud, 1.0f));
    // Once it is over the start of the tone, which is a click.
    EXPECT_NEAR(moves.back(), 0.0f, 0.02f) << hz << " " << loud;
  }
}

TEST(EqualizerTest, WithoutARangeAThresholdDoesNothing) {
  const Sound in = Noise(9600, 0.5f);
  for (EqualizerBand band : Kinds(1000.0f, 1.0f)) {
    const Sound plain = Equalized(in, Only(band));
    band.threshold_db = -60.0f;
    EXPECT_EQ(Equalized(in, Only(band)), plain);
    band.range_db = -12.0f;
    EXPECT_EQ(Equalized(in, Only(band)) == plain, IsCut(band.shape)) << Describe(band, kRate);
    band.on = false;
    EXPECT_EQ(Equalized(in, Only(band)), in);
  }
}

TEST(EqualizerTest, NoBandIsMovedByWhatAnotherDoes) {
  auto settings = Only({.hz = 1000.0f, .range_db = -12.0f, .threshold_db = -21.0f});
  const Sound in = Sine(24000, 1000.0f, Gain(-12.0f));
  for (size_t other : {0u, 2u})
    for (float gain : {-18.0f, 18.0f}) {
      auto both = settings;
      both.bands[other] = {.hz = 1000.0f, .gain_db = gain};
      EXPECT_NEAR(Moves(both, in).back(), -6.0f, 0.3f) << other << " by " << gain;
    }
}

TEST(EqualizerTest, ABandHearsWhereItHasBeenMovedTo) {
  auto settings = Only({.hz = 200.0f, .range_db = -12.0f, .threshold_db = -30.0f});
  Sound in = Sine(72000, 4000.0f, Gain(-6.0f));
  Equalizer equalizer;
  equalizer.Prepare(kRate);
  size_t at = 0;
  for (const auto& [hz, moved] : {std::pair{200.0f, 0.0f}, {4000.0f, -12.0f}, {200.0f, 0.0f}}) {
    settings.bands[1].hz = hz;
    // Long enough to have let go.
    Play(equalizer, settings, in, at, at + 24000);
    EXPECT_NEAR(equalizer.MovedDb(1), moved, 0.3f) << at;
    at += 24000;
  }
}

// Until what is heard is two thirds of the way, and back by as much.
TEST(EqualizerTest, ABandTakesAsLongAtAnyRate) {
  for (const auto& [rate, range] : {std::pair{kRates[0], -12.0f},
                                    {kRates[1], -12.0f},
                                    {kRates[2], -12.0f},
                                    {kRates[0], 12.0f},
                                    {kRates[2], 12.0f}}) {
    const auto settings = Only({.hz = 2000.0f, .range_db = range, .threshold_db = -40.0f});
    const auto half = static_cast<size_t>(rate / 2.0f);
    const auto level = [&](size_t i) { return i < half ? 0.5f : 0.001f; };
    // A quarter of a cycle apart, so that together they give the height at each sample.
    std::array<Sound, 2> outs{Sound(2 * half), Sound(2 * half)};
    for (size_t i = 0; i < 2 * half; ++i) {
      const float turn = 2.0f * std::numbers::pi_v<float> *
                         std::fmod(2000.0f * static_cast<float>(i) / rate, 1.0f);
      outs[0][i] = level(i) * std::sin(turn), outs[1][i] = level(i) * std::cos(turn);
    }
    for (Sound& out : outs) out = Equalized(std::move(out), settings, rate);
    const auto after = [&](size_t start, const auto& there) {
      size_t i = start + static_cast<size_t>(0.004f * rate);  // Past the ringing.
      while (i + 1 < 2 * half && !there(Db(std::hypot(outs[0][i], outs[1][i]) / level(i)))) ++i;
      return static_cast<float>(i - start) / rate;
    };
    const auto share = [range = range](float db) { return db / range; };
    EXPECT_NEAR(after(0, [&](float db) { return share(db) > 0.632f; }), 0.011f, 0.0015f)
        << range << ", " << rate;
    EXPECT_NEAR(after(half, [&](float db) { return share(db) < 0.368f; }), 0.13f, 0.006f)
        << range << ", " << rate;
  }
}

TEST(EqualizerTest, ADynamicBandIsTheSameInAnyBlocksAndAfterAReset) {
  auto settings = Only({.hz = 300.0f, .range_db = -12.0f, .threshold_db = -30.0f});
  settings.bands[3] = {.shape = BandShape::kHighShelf,
                       .hz = 5000.0f,
                       .gain_db = 3.0f,
                       .range_db = 6.0f,
                       .threshold_db = -20.0f};
  const Sound in = Noise(8000, 0.5f), expected = Equalized(in, settings);
  Equalizer equalizer;
  equalizer.Prepare(kRate);
  for (int pass = 0; pass < 2; ++pass) {
    Sound out = in;
    for (size_t at = 0, size = 1; at < out.size(); at += size, size = size % 130 + 7)
      Play(equalizer, settings, out, at, at + size);
    EXPECT_EQ(out, expected) << pass;
    equalizer.Reset();
  }
}

TEST(EqualizerTest, ADynamicBandHearsOnlyThePartItIsOn) {
  const Sound tone = Sine(9600, 1000.0f, 0.5f);
  const Pair middle{tone, tone}, sides = Opposite(tone);
  const EqualizerBand band{.hz = 1000.0f, .range_db = -12.0f, .threshold_db = -40.0f};
  for (const auto& [part, sound, moved] : {std::tuple{StereoPart::kMid, &middle, -12.0f},
                                           {StereoPart::kMid, &sides, 0.0f},
                                           {StereoPart::kSide, &middle, 0.0f},
                                           {StereoPart::kSide, &sides, -12.0f}}) {
    Equalizer equalizer;
    equalizer.Prepare(kRate);
    Pair out = *sound;
    equalizer.Process(Only(On(part, band)), out.left.data(), out.right.data(), 9600);
    EXPECT_NEAR(equalizer.MovedDb(1), moved, 0.05f);
    if (moved == 0.0f) EXPECT_EQ(out, *sound);
  }
  // Mono has no side to hear.
  Equalizer mono;
  mono.Prepare(kRate);
  Sound out = tone;
  mono.Process(Only(On(StereoPart::kSide, band)), out.data(), nullptr, 9600);
  EXPECT_EQ(mono.MovedDb(1), 0.0f);
}

TEST(EqualizerTest, AToneIsAsLoudOnEitherSideOrBothOrAPart) {
  const Sound tone = Sine(24000, 1000.0f, Gain(-12.0f)), none(24000);
  // Half way, where a different level would show.
  const EqualizerBand band{.hz = 1000.0f, .range_db = -12.0f, .threshold_db = -21.0f};
  const auto moved = [](const EqualizerBand& band, Pair sound) {
    Equalizer equalizer;
    equalizer.Prepare(kRate);
    equalizer.Process(Only(band), sound.left.data(), sound.right.data(), 24000);
    return equalizer.MovedDb(1);
  };
  EXPECT_NEAR(moved(band, {tone, tone}), -6.0f, 0.3f);
  EXPECT_NEAR(moved(band, {tone, none}), -6.0f, 0.3f);
  EXPECT_NEAR(moved(band, {none, tone}), -6.0f, 0.3f);
  EXPECT_NEAR(moved(On(StereoPart::kMid, band), {tone, tone}), -6.0f, 0.3f);
  EXPECT_NEAR(moved(On(StereoPart::kSide, band), Opposite(tone)), -6.0f, 0.3f);
}

TEST(EqualizerTest, ANewRateIsAFreshStart) {
  const auto settings = Only({.hz = 3000.0f, .range_db = -12.0f, .threshold_db = -30.0f});
  // Not a whole number of steps, so that it stops within one.
  const Sound in = Noise(8007, 0.2f), expected = Equalized(in, settings, 96000.0f);
  Equalizer equalizer;
  for (float rate : {44100.0f, 96000.0f, 96000.0f}) {
    equalizer.Prepare(rate);
    Sound out = in;
    Play(equalizer, settings, out);
    EXPECT_EQ(out == expected, rate == 96000.0f);
  }
}

TEST(EqualizerTest, ARangeThatTakesAwayARingDoesntShortenItsTail) {
  EqualizerBand band{.hz = 30.0f, .gain_db = 18.0f, .octaves = 0.1f};
  const float still = Equalizer::Tail(Only(band), kRate);
  EXPECT_GT(still, 1.0f);
  band.range_db = -18.0f;
  EXPECT_GT(Equalizer::Tail(Only(band), kRate), still - 0.001f);
}

TEST(EqualizerTest, ABandWithoutARangeForgetsWhatItHeard) {
  // As slow to fall quiet as one gets.
  const EqualizerBand band{
      .hz = 30.0f, .octaves = 0.1f, .range_db = -12.0f, .threshold_db = -60.0f};
  auto still = band, off = band, cut = band;
  still.range_db = 0.0f;
  off.on = false;
  cut.shape = BandShape::kLowCut;
  for (const EqualizerBand& between : {still, off, cut}) {
    Equalizer equalizer;
    equalizer.Prepare(kRate);
    Sound loud = Sine(48000, 30.0f, 1.0f), silence(96000);
    Play(equalizer, Only(band), loud);
    EXPECT_LT(equalizer.MovedDb(1), -11.0f);
    Play(equalizer, Only(between), silence);
    EXPECT_EQ(equalizer.MovedDb(1), 0.0f);
    silence = Sound(960);
    Play(equalizer, Only(band), silence);
    EXPECT_EQ(equalizer.MovedDb(1), 0.0f);
  }
}

TEST(EqualizerTest, OneBandNeverMakesWhatIsLouderComeOutQuieter) {
  for (float range : {-18.0f, -9.0f, -3.0f}) {
    float before = -100.0f;
    for (float level = -32.0f; level <= 0.0f; level += 2.0f) {
      const Sound out = Equalized(Sine(24000, 1000.0f, Gain(level)),
                                  Only({.hz = 1000.0f, .range_db = range, .threshold_db = -30.0f}));
      const float db = Db(Peak({out.begin() + 14400, out.end()}));
      EXPECT_GT(db, before - 0.05f) << range << " at " << level;
      before = db;
    }
  }
}

// A band hears half as much where a bell has half its gain, at any rate.
TEST(EqualizerTest, ABellHearsAsWideAsItIs) {
  for (float rate : kRates)
    for (const auto& [hz, octaves] :
         {std::pair{1000.0f, 1.0f}, {6500.0f, 1.2f}, {10000.0f, 1.0f}, {8000.0f, 0.3f}}) {
      const EqualizerBand band{
          .hz = hz, .octaves = octaves, .range_db = -8.0f, .threshold_db = -24.0f};
      // For a tone that much quieter than the middle of the span.
      const auto moved = [&](float at, float level) {
        return Moves(Only(band), Sine(static_cast<size_t>(rate / 4.0f), at, Gain(level), rate),
                     rate)
            .back();
      };
      const float middle = -24.0f + 0.5f * band.SpanDb();
      EXPECT_NEAR(moved(hz, middle), -4.0f, 0.1f) << hz << ", " << rate;
      const float ratio = std::exp2(0.5f * octaves);
      // Heard as loud together as two that are 6 dB down.
      const float edges = moved(hz / ratio, middle + 6.0f) + moved(hz * ratio, middle + 6.0f);
      EXPECT_NEAR(edges, -8.0f, 1.25f) << hz << ", " << rate;
    }
}

TEST(EqualizerTest, ABandHearsItsMiddleHoweverLowOrHigh) {
  for (float rate : {32000.0f, 44100.0f, 384000.0f})
    for (float hz : {20.0f, 0.47f * rate}) {
      if (hz > 20000.0f) continue;
      const auto moves = Moves(Only({.hz = hz, .octaves = 0.2f, .range_db = -8.0f}),
                               Sine(static_cast<size_t>(rate), hz, 1.0f, rate), rate);
      EXPECT_NEAR(moves.back(), -8.0f, 0.1f) << hz << ", " << rate;
    }
}

// As a share of the note, once it has settled.
float Harmonics(const Sound& out, float hz) {
  const Sound late(out.end() - 48000, out.end());  // A second, so whole cycles of each.
  double others = 0.0;
  for (int i = 2; i <= 40; ++i) others += std::pow(10.0, Measured(late, hz * i, kRate) / 10.0);
  return static_cast<float>(10.0 * std::log10(others)) - Measured(late, hz, kRate);
}

TEST(EqualizerTest, AHeldBassNoteStaysClean) {
  for (float hz : {40.0f, 55.0f, 110.0f})
    for (float range : {-18.0f, 12.0f})
      for (BandShape shape : {BandShape::kBell, BandShape::kLowShelf}) {
        // Half way through its span, where it moves the most.
        EqualizerBand band{.shape = shape, .hz = 80.0f, .range_db = range};
        band.threshold_db = -12.0f - 0.5f * band.SpanDb();
        const auto settings = Only(band);
        const Sound out = Equalized(Sine(96000, hz, Gain(-12.0f)), settings);
        EXPECT_LT(Harmonics(out, hz), -80.0f) << hz << " Hz, " << range;
      }
}

TEST(EqualizerTest, NothingClicksWhenADynamicBandIsMoved) {
  const EqualizerBand band{.hz = 100.0f, .range_db = -18.0f, .threshold_db = -40.0f};
  std::vector<EqualizerBand> places(8, band);
  places[1].range_db = 12.0f;
  places[2].threshold_db = 0.0f;
  places[3].shape = BandShape::kLowCut;
  places[4].on = false;
  places[5].hz = 4000.0f;
  places[6].shape = BandShape::kHighShelf;
  places[7] = {.hz = 100.0f, .gain_db = 12.0f};
  const Sound in = Sine(48000, 100.0f, 0.1f);
  for (const EqualizerBand& from : places)
    for (const EqualizerBand& to : places) {
      Equalizer equalizer;
      equalizer.Prepare(kRate);
      Sound out = in;
      Play(equalizer, Only(from), out, 0, 14520);
      Play(equalizer, Only(to), out, 14520);
      const float steady = std::max(Roughness({out.begin() + 12000, out.begin() + 14400}),
                                    Roughness({out.end() - 4800, out.end()}));
      EXPECT_LT(Roughness({out.begin() + 14510, out.end()}), 4.0f * steady + 0.002f)
          << Describe(from, from.range_db) << " to " << Describe(to, to.range_db);
    }
}

TEST(EqualizerTest, ABypassIsWhatCameIn) {
  const Sound in = Noise(48000, 0.3f);
  EqualizerSettings settings = Only({.hz = 100.0f, .gain_db = 18.0f, .octaves = 0.1f});
  settings.output_db = 6.0f;
  EqualizerSettings bypassed = settings;
  bypassed.bypassed = true;
  EXPECT_EQ(Equalized(in, bypassed), in);
  // And switched on in mid-song, it becomes so.
  Equalizer equalizer;
  equalizer.Prepare(kRate);
  Sound out = in;
  Play(equalizer, settings, out, 0, 4800);
  Play(equalizer, bypassed, out, 4800);
  for (size_t i = 14400; i < in.size(); ++i) ASSERT_EQ(out[i], in[i]) << i;
}

TEST(EqualizerTest, ItGetsOverAHugeOrBrokenSample) {
  constexpr float kInfinity = std::numeric_limits<float>::infinity();
  EqualizerSettings settings;
  for (EqualizerBand& band : settings.bands) band = {.hz = 1000.0f, .gain_db = 18.0f};
  for (float bad : {std::numeric_limits<float>::quiet_NaN(), kInfinity, -kInfinity, 1e38f})
    for (const EqualizerSettings& each : {settings, EqualizerSettings{}}) {
      Sound sound = Sine(96000, 200.0f, 0.1f);
      const Sound fine = Equalized(sound, each);
      sound[1000] = bad;
      const Sound out = Equalized(sound, each);
      for (float s : out) ASSERT_TRUE(std::isfinite(s)) << bad;
      for (size_t i = 72000; i < out.size(); ++i) ASSERT_NEAR(out[i], fine[i], 1e-3f) << bad;
    }
}

TEST(EqualizerTest, ItIsTheSameInAnyBlocksAndAfterAReset) {
  EqualizerSettings settings = Only({.hz = 300.0f, .gain_db = 12.0f, .octaves = 0.3f});
  settings.bands[3] = {.shape = BandShape::kHighCut, .slope = FilterSlope::k24, .hz = 5000.0f};
  settings.output_db = 3.0f;
  const EqualizerSettings before = Only({.hz = 9000.0f, .gain_db = -12.0f});
  const Sound in = Noise(8000, 0.5f);
  Equalizer whole;
  whole.Prepare(kRate);
  Sound expected = in;
  Play(whole, before, expected, 0, 1003);  // So that it is still moving in what follows.
  Play(whole, settings, expected, 1003);
  Equalizer equalizer;
  equalizer.Prepare(kRate);
  for (int pass = 0; pass < 2; ++pass) {
    Sound out = in;
    Play(equalizer, before, out, 0, 1003);
    for (size_t at = 1003, size = 1; at < out.size(); at += size, size = size % 130 + 7)
      Play(equalizer, settings, out, at, at + size);
    EXPECT_EQ(out, expected) << pass;
    equalizer.Reset();
  }
}

TEST(EqualizerTest, ItIsQuietOnceItsTailIsOver) {
  for (float hz : {20.0f, 60.0f, 1000.0f, 20000.0f})
    for (float octaves : {0.1f, 1.0f, 4.0f})
      for (EqualizerBand band : Kinds(hz, octaves)) {
        EqualizerSettings settings;
        // The most that they can ring together.
        for (EqualizerBand& each : settings.bands) each = band;
        const double tail = Equalizer::Tail(settings, kRate);
        const auto rung = static_cast<size_t>(std::min(2.0 * tail + 0.05, 8.0) * kRate);
        const auto left = static_cast<size_t>(tail * kRate);
        Sound sound = Sine(rung, hz, 1.0f);
        sound.resize(rung + left + 4800);
        const Sound out = Equalized(std::move(sound), settings);
        EXPECT_LT(Peak({out.end() - 4800, out.end()}), 0.001f) << Describe(band, kRate) << tail;
        EXPECT_LT(tail, 40.0);
      }
  EXPECT_LT(Equalizer::Tail({}, kRate), 0.3);
  // One that is flat until something is loud rings as it does then.
  const auto dynamic =
      Only({.hz = 30.0f, .octaves = 0.1f, .range_db = 18.0f, .threshold_db = -60.0f});
  Sound sound = Sine(4 * 48000, 30.0f, 1.0f);
  sound.resize(sound.size() + static_cast<size_t>(Equalizer::Tail(dynamic, kRate) * kRate) + 4800);
  const Sound out = Equalized(std::move(sound), dynamic);
  EXPECT_LT(Peak({out.end() - 4800, out.end()}), 0.001f);
}

// A host asks as a knob turns, and what rang before still does.
TEST(EqualizerTest, TheTailCoversAMoveToAShorterOne) {
  EqualizerSettings ringing = Only({.hz = 25.0f, .gain_db = 18.0f, .octaves = 0.1f});
  for (const EqualizerSettings& to :
       {Only({.hz = 25.0f, .gain_db = 1.0f, .octaves = 4.0f}), EqualizerSettings{}}) {
    Equalizer equalizer;
    equalizer.Prepare(kRate);
    Sound sound = Sine(4 * 48000, 25.0f, 1.0f);
    Play(equalizer, ringing, sound);
    const double tail = Equalizer::Tail(to, kRate);
    Sound silence(static_cast<size_t>(tail * kRate) + 48000);
    Play(equalizer, to, silence);
    EXPECT_LT(Peak({silence.end() - 48000, silence.end()}), 0.001f);
  }
}

}  // namespace
}  // namespace audio
