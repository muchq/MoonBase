#include "domains/media/libs/audio/dsp/overdrive.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <complex>
#include <functional>
#include <numbers>
#include <random>
#include <vector>

#include "domains/media/libs/audio/dsp/level.h"
#include "domains/media/libs/audio/testing/signal.h"

namespace audio {
namespace {

using testing::LargestStep;

constexpr double kTwoPi = 2.0 * std::numbers::pi;
constexpr OverdriveShape kAll[] = {OverdriveShape::kTape, OverdriveShape::kTube,
                                   OverdriveShape::kClip, OverdriveShape::kFold};
constexpr float kRates[] = {44100.0f, 48000.0f, 96000.0f, 192000.0f};

float Db(double gain) { return static_cast<float>(20.0 * std::log10(std::max(gain, 1e-12))); }

std::vector<float> Sine(float hz, float size, size_t samples, float rate) {
  std::vector<float> out(samples);
  for (size_t i = 0; i < samples; ++i)
    out[i] = size *
             static_cast<float>(std::sin(
                 std::fmod(static_cast<double>(hz) * static_cast<double>(i) / rate, 1.0) * kTwoPi));
  return out;
}

double Rms(const std::vector<float>& sound) {
  double sum = 0.0;
  for (float s : sound) sum += static_cast<double>(s) * s;
  return std::sqrt(sum / static_cast<double>(sound.size()));
}

double Mean(const std::vector<float>& sound) {
  double sum = 0.0;
  for (float s : sound) sum += s;
  return sum / static_cast<double>(sound.size());
}

// A tenth of a second has a place of its own for every 10 Hz.
constexpr float kApart = 10.0f;

// The Fourier transform of `size` values that are `apart`, whose factors are all small.
std::vector<std::complex<double>> Transform(const float* in, size_t size, size_t apart = 1) {
  if (size == 1) return {static_cast<double>(*in)};
  size_t factor = 2;
  while (size % factor != 0) ++factor;
  const size_t part = size / factor;
  std::vector<std::complex<double>> out(size);
  for (size_t f = 0; f < factor; ++f) {
    const auto found = Transform(in + f * apart, part, factor * apart);
    for (size_t k = 0; k < size; ++k)
      out[k] += found[k % part] * std::polar(1.0, -kTwoPi * static_cast<double>(f * k % size) /
                                                      static_cast<double>(size));
  }
  return out;
}

// The amplitude at each multiple of that up to 20 kHz.
std::vector<double> Spectrum(const std::vector<float>& tenth) {
  const auto all = Transform(tenth.data(), tenth.size());
  std::vector<double> found;
  for (size_t k = 0; k <= 2000; ++k)
    found.push_back(2.0 * std::abs(all[k]) / static_cast<double>(tenth.size()));
  return found;
}

// The loudest thing from 0 to `to_hz` that isn't a harmonic, next to the loudest that is.
float Folded(const std::vector<double>& spectrum, float hz, float to_hz) {
  const auto step = static_cast<size_t>(std::lround(hz / kApart));
  double most = 0.0;
  for (size_t k = 1; k <= static_cast<size_t>(to_hz / kApart); ++k)
    if (k % step != 0) most = std::max(most, spectrum[k]);
  return Db(most / *std::ranges::max_element(spectrum));
}

class OverdriveTest : public ::testing::Test {
 protected:
  std::vector<float> Play(std::vector<float> sound, float rate = 48000.0f) {
    Overdrive overdrive;
    overdrive.Prepare(rate);
    peak = overdrive.Process(settings, sound.data(), nullptr, static_cast<int>(sound.size()));
    return sound;
  }
  // The last tenth of a second of a sine, once it has settled.
  std::vector<float> Tone(float hz, float size = 1.0f, float rate = 48000.0f) {
    const auto tenth = static_cast<size_t>(rate / kApart);
    const auto out = Play(Sine(hz, size, 5 * tenth, rate), rate);
    return {out.end() - static_cast<std::ptrdiff_t>(tenth), out.end()};
  }
  // Its harmonics, the fundamental first.
  std::vector<double> Harmonics(float hz, float size = 1.0f, float rate = 48000.0f) {
    const auto spectrum = Spectrum(Tone(hz, size, rate));
    std::vector<double> found;
    const auto step = static_cast<size_t>(std::lround(hz / kApart));
    for (size_t k = step; k < spectrum.size(); k += step) found.push_back(spectrum[k]);
    return found;
  }

  OverdriveSettings settings;
  float peak = 0.0f;
};

TEST_F(OverdriveTest, TapeAddsOddHarmonicsThatGrowWithTheDrive) {
  float before = -100.0f;
  for (float drive : {0.0f, 12.0f, 24.0f, 36.0f}) {
    settings.drive_db = drive;
    const auto h = Harmonics(200.0f, 0.25f);
    EXPECT_GT(Db(h[2] / h[0]), before + 1.0f) << drive;
    before = Db(h[2] / h[0]);
    EXPECT_LT(Db(h[1] / h[0]), -90.0f) << drive;
    EXPECT_LT(Db(h[3] / h[0]), -90.0f) << drive;
  }
  EXPECT_GT(before, -11.0f) << "All but square, by the end";
}

TEST_F(OverdriveTest, TubeAddsEvenHarmonicsAsWellAtAnyDrive) {
  settings.shape = OverdriveShape::kTube;
  for (float drive : {0.0f, 6.0f, 12.0f, 24.0f, 36.0f}) {
    settings.drive_db = drive;
    const auto h = Harmonics(200.0f, 0.25f);
    EXPECT_GT(Db(h[1] / h[0]), -35.0f) << drive;
    EXPECT_GT(Db(h[2] / h[0]), -60.0f) << drive;
    if (drive < 10.0f) EXPECT_GT(h[1], h[2]) << drive;
    if (drive > 20.0f) EXPECT_GT(Db(h[1] / h[0]), -20.0f) << drive;
  }
}

TEST_F(OverdriveTest, ClipLeavesASoundAloneUntilItReachesTheTop) {
  settings.shape = OverdriveShape::kClip;
  settings.drive_db = 12.0f;
  const auto under = Harmonics(200.0f, 0.24f);
  for (size_t i = 1; i < under.size(); ++i) EXPECT_LT(Db(under[i] / under[0]), -100.0f) << i;
  const auto over = Harmonics(200.0f, 0.5f);
  EXPECT_GT(Db(over[2] / over[0]), -20.0f);
  EXPECT_LT(Db(over[1] / over[0]), -90.0f);
}

TEST_F(OverdriveTest, FoldMovesTheSoundUpIntoItsHarmonics) {
  settings.shape = OverdriveShape::kFold;
  settings.drive_db = 23.6f;  // Where the note itself all but goes.
  const auto h = Harmonics(200.0f, 0.5f);
  EXPECT_LT(h[0], 0.05 * h[2]);
  for (size_t i = 1; i < h.size(); i += 2) EXPECT_LT(h[i], 1e-4) << i;
}

// Up to 16 kHz each harmonic is as strong as the shape itself would make it, worked out here
// from a wave with no sample rate.
TEST_F(OverdriveTest, TheHarmonicsAreThoseOfTheShape) {
  const std::function<double(double)> ideal[] = {
      [](double x) { return x / std::sqrt(1.0 + x * x); },
      nullptr,
      [](double x) { return std::clamp(x, -1.0, 1.0); },
      [](double x) { return std::sin(x); },
  };
  for (OverdriveShape shape : {OverdriveShape::kTape, OverdriveShape::kClip, OverdriveShape::kFold})
    for (float drive : {12.0f, 36.0f}) {
      const double gain = Gain(shape == OverdriveShape::kFold ? 0.75f * drive : drive);
      const auto strength = [&](size_t harmonic) {
        constexpr int kSteps = 2000;
        double sum = 0.0;
        for (int i = 0; i < kSteps; ++i) {
          const double turn = kTwoPi * (i + 0.5) / kSteps;
          sum += ideal[static_cast<size_t>(shape)](gain * std::sin(turn)) *
                 std::sin(static_cast<double>(harmonic) * turn);
        }
        return std::abs(2.0 * sum / kSteps);
      };
      std::vector<double> strengths;
      for (size_t harmonic = 1; harmonic <= 19; harmonic += 2)
        strengths.push_back(strength(harmonic));
      for (float rate : kRates) {
        settings = {.shape = shape, .drive_db = drive};
        const auto h = Harmonics(800.0f, 1.0f, rate);
        const double level = h[0] / strengths[0];
        for (size_t i = 1; i < strengths.size(); ++i)
          EXPECT_NEAR(h[2 * i] / level, strengths[i], 0.003)
              << static_cast<int>(shape) << " " << rate << " " << drive << " " << 2 * i + 1;
      }
    }
}

// As loud as can be, at the top of a piano and an octave over it. Under the note is where
// nothing would cover it.
TEST_F(OverdriveTest, AHighNoteAtFullDriveFoldsNothingBackThatCanBeHeard) {
  struct Case {
    float hz, under_db, any_db;
  };
  for (const Case& c : {Case{4190.0f, -68.0f, -64.0f}, Case{8370.0f, -60.0f, -59.0f}})
    for (OverdriveShape shape : kAll)
      for (float rate : kRates) {
        settings = {.shape = shape, .drive_db = 36.0f};
        const auto spectrum = Spectrum(Tone(c.hz, 1.0f, rate));
        const auto which = ::testing::Message()
                           << static_cast<int>(shape) << " " << rate << " " << c.hz;
        EXPECT_LT(Folded(spectrum, c.hz, c.hz), c.under_db) << which;
        EXPECT_LT(Folded(spectrum, c.hz, 20000.0f), c.any_db) << which;
      }
}

TEST_F(OverdriveTest, ShapedPlainlyAHighNoteFoldsBackALot) {
  auto plain = Sine(4190.0f, Gain(36.0f), 4800, 48000.0f);
  for (float& s : plain) s = std::clamp(s, -1.0f, 1.0f);
  EXPECT_GT(Folded(Spectrum(plain), 4190.0f, 4190.0f), -25.0f);
}

TEST_F(OverdriveTest, NoShapeLeavesAnOffset) {
  for (OverdriveShape shape : kAll)
    for (float drive : {0.0f, 12.0f, 36.0f}) {
      settings = {.shape = shape, .drive_db = drive};
      EXPECT_NEAR(Mean(Tone(200.0f, 0.5f)), 0.0, 1e-3) << static_cast<int>(shape) << " " << drive;
      // Nor of a sound that is uneven to begin with.
      auto uneven = Sine(200.0f, 0.4f, 48000, 48000.0f);
      const auto octave = Sine(400.0f, 0.2f, 48000, 48000.0f);
      for (size_t i = 0; i < uneven.size(); ++i) uneven[i] += 2.0f * octave[i] * octave[i];
      const auto out = Play(uneven);
      EXPECT_NEAR(Mean({out.end() - 4800, out.end()}), 0.0, 1e-3)
          << static_cast<int>(shape) << " " << drive;
    }
}

// The driven sound is measured against the dry one, which is late by a whole number of samples.
TEST_F(OverdriveTest, TheDrivenSoundLinesUpWithTheDry) {
  for (float rate : kRates)
    for (float hz : {200.0f, 5000.0f, 15000.0f}) {
      const auto tenth = static_cast<size_t>(rate / kApart);
      const auto in = Sine(hz, 0.001f, 5 * tenth, rate);  // Too quiet to bend.
      const auto out = Play(in, rate);
      std::complex<double> dry = 0.0, driven = 0.0;
      for (size_t i = 4 * tenth; i < 5 * tenth; ++i) {
        const auto turn = std::polar(1.0, kTwoPi * static_cast<double>(hz) *
                                              static_cast<double>(i) / static_cast<double>(rate));
        dry += turn * static_cast<double>(in[i - Overdrive::latency()]);
        driven += turn * static_cast<double>(out[i]);
      }
      const double late = std::arg(driven / dry) / kTwoPi / static_cast<double>(hz);
      EXPECT_LT(std::abs(late) * static_cast<double>(hz), 0.006) << rate << " " << hz;
    }
}

// So nothing is hollowed out half way.
TEST_F(OverdriveTest, HalfAndHalfLosesNothing) {
  settings.drive_db = 0.0f;
  for (float hz : {100.0f, 1000.0f, 10000.0f, 18000.0f}) {
    const auto at = [&](float mix) {
      settings.mix = mix;
      return Rms(Tone(hz, 0.01f));
    };
    EXPECT_NEAR(at(0.5f), 0.5 * (at(0.0f) + at(1.0f)), 0.002 * at(0.0f)) << hz;
  }
}

TEST_F(OverdriveTest, WithNoneOfItMixedInTheSoundIsOnlyLate) {
  const auto in = Sine(1000.0f, 0.7f, 4800, 48000.0f);
  for (bool bypassed : {false, true}) {
    settings = {.drive_db = 30.0f, .bypassed = bypassed};
    if (!bypassed) settings.mix = 0.0f;
    if (bypassed) settings.output_db = -12.0f;
    const auto out = Play(in);
    constexpr auto kLate = static_cast<size_t>(Overdrive::latency());
    for (size_t i = 0; i < out.size(); ++i)
      ASSERT_EQ(out[i], i < kLate ? 0.0f : in[i - kLate]) << bypassed << " " << i;
  }
}

TEST_F(OverdriveTest, MoreDriveIsNoLouder) {
  for (OverdriveShape shape : kAll)
    for (float hz : {200.0f, 3000.0f, 10000.0f})
      for (float drive = 0.0f; drive <= 36.0f; drive += 4.5f) {
        settings = {.shape = shape, .drive_db = drive};
        const float db = Db(Rms(Tone(hz, Gain(-12.0f))) * std::numbers::sqrt2) + 12.0f;
        const auto which = ::testing::Message()
                           << static_cast<int>(shape) << " " << hz << " " << drive;
        EXPECT_LT(db, 0.25f) << which;
        // What folding makes of a high note is mostly too high to hear.
        if (hz < 5000.0f)
          EXPECT_GT(db, -0.25f) << which;
        else if (shape != OverdriveShape::kFold)
          EXPECT_GT(db, -1.0f) << which;
      }
}

TEST_F(OverdriveTest, AnEvenlyMixedSoundIsNearlyAsLoudAtAnyDrive) {
  std::mt19937 random(1);
  std::normal_distribution<float> noise(0.0f, 1.0f);
  std::vector<float> in(48000);
  float low = 0.0f;
  for (float& s : in) s = low += 0.05f * (noise(random) - low);
  const float size = Gain(-15.0f) / static_cast<float>(Rms(in));
  for (float& s : in) s *= size;
  for (OverdriveShape shape : kAll)
    for (float drive : {0.0f, 9.0f, 18.0f, 27.0f, 36.0f}) {
      settings = {.shape = shape, .drive_db = drive};
      EXPECT_NEAR(Db(Rms(Play(in)) / Rms(in)), 0.0f, 2.0f)
          << static_cast<int>(shape) << " " << drive;
    }
}

TEST_F(OverdriveTest, ToneTakesTheTopOffTheDrivenSoundOnly) {
  settings = {.shape = OverdriveShape::kClip, .drive_db = 36.0f};
  const auto open = Harmonics(200.0f);
  settings.tone_hz = 2000.0f;
  const auto dark = Harmonics(200.0f);
  EXPECT_NEAR(Db(dark[0] / open[0]), 0.0f, 0.1f);
  EXPECT_NEAR(Db(dark[20] / open[20]), -13.2f, 0.5f) << "12 dB an octave";
  settings = {.drive_db = 0.0f, .tone_hz = 500.0f, .mix = 0.0f};
  EXPECT_NEAR(Rms(Tone(10000.0f, 0.1f)), 0.1 / std::numbers::sqrt2, 1e-4);
}

TEST_F(OverdriveTest, OutputTurnsAllOfItUpOrDown) {
  for (float mix : {0.0f, 0.5f, 1.0f}) {
    settings = {.mix = mix};
    const double before = Rms(Tone(500.0f));
    settings.output_db = -6.0f;
    EXPECT_NEAR(Db(Rms(Tone(500.0f)) / before), -6.0f, 0.01f) << mix;
  }
}

TEST_F(OverdriveTest, SoundsTheSameAtAnySampleRate) {
  for (OverdriveShape shape : kAll) {
    settings = {.shape = shape, .drive_db = 24.0f};
    const auto at = Harmonics(500.0f, 0.5f, 48000.0f);
    for (float rate : kRates) {
      const auto other = Harmonics(500.0f, 0.5f, rate);
      for (size_t i = 0; i < 30; ++i)
        EXPECT_NEAR(other[i], at[i], 0.004) << static_cast<int>(shape) << " " << rate << " " << i;
    }
  }
}

TEST_F(OverdriveTest, MovingAnythingNeverClicks) {
  const OverdriveSettings from{.drive_db = 6.0f};
  const auto change = [&](const std::function<void(OverdriveSettings&)>& move) {
    settings = from;
    move(settings);
    return settings;
  };
  const OverdriveSettings moved[] = {
      change([](auto& s) { s.shape = OverdriveShape::kTube; }),
      change([](auto& s) { s.shape = OverdriveShape::kClip; }),
      change([](auto& s) { s.shape = OverdriveShape::kFold; }),
      change([](auto& s) { s.drive_db = 18.0f; }),
      change([](auto& s) { s.tone_hz = 500.0f; }),
      change([](auto& s) { s.output_db = 6.0f; }),
      change([](auto& s) { s.mix = 0.0f; }),
      change([](auto& s) { s.bypassed = true; }),
  };
  for (const auto& to : moved)
    for (bool back : {false, true}) {
      const auto sine = Sine(100.0f, 0.5f, 19320, 48000.0f);  // The change is near a peak.
      const auto steady = [&](const OverdriveSettings& at) {
        settings = at;
        auto out = Play(sine);
        return LargestStep({out.begin() + 9600, out.end()});
      };
      const float most = std::max(steady(from), steady(to));
      Overdrive overdrive;
      overdrive.Prepare(48000.0f);
      auto out = sine;
      overdrive.Process(back ? to : from, out.data(), nullptr, 9720);
      overdrive.Process(back ? from : to, out.data() + 9720, nullptr, 9600);
      EXPECT_LT(LargestStep({out.begin() + 9000, out.end()}), 1.6f * most)
          << &to - moved << " " << back;
    }
}

TEST_F(OverdriveTest, OpeningOrClosingTheToneHardlyDips) {
  struct Case {
    float hz, tone_hz;
  };
  for (const Case& c : {Case{400.0f, 500.0f}, Case{1000.0f, 2000.0f}, Case{10000.0f, 19000.0f}})
    for (bool opening : {false, true}) {
      auto sound = Sine(c.hz, 0.1f, 14400, 48000.0f);
      const OverdriveSettings open, closed{.tone_hz = c.tone_hz};
      Overdrive overdrive;
      overdrive.Prepare(48000.0f);
      overdrive.Process(opening ? closed : open, sound.data(), nullptr, 9600);
      overdrive.Process(opening ? open : closed, sound.data() + 9600, nullptr, 4800);
      // Whole cycles of each. Half open, the two are a little out of step.
      const auto size = [&](size_t at) {
        const auto start = sound.begin() + static_cast<std::ptrdiff_t>(at);
        return Rms({start, start + 240});
      };
      const double before = size(9360), after = size(14160);
      for (size_t at = 9600; at < 14400; at += 24)
        if (at + 240 <= 14400)
          EXPECT_GT(size(at), 0.85 * std::min(before, after))
              << c.hz << " " << opening << " " << at;
      EXPECT_GT(opening ? after / before : before / after, 1.001) << c.hz;
    }
}

TEST_F(OverdriveTest, EachSideIsDrivenByItself) {
  const auto left = Sine(300.0f, 0.2f, 9600, 48000.0f);
  const auto right = Sine(700.0f, 0.8f, 9600, 48000.0f);
  for (OverdriveShape shape : kAll) {
    settings = {.shape = shape, .drive_db = 24.0f, .tone_hz = 3000.0f, .mix = 0.8f};
    auto l = left, r = right;
    Overdrive overdrive;
    overdrive.Prepare(48000.0f);
    EXPECT_NEAR(overdrive.Process(settings, l.data(), r.data(), 9600), 0.8f, 1e-3f)
        << "The higher of the two";
    EXPECT_EQ(l, Play(left)) << static_cast<int>(shape);
    EXPECT_EQ(r, Play(right)) << static_cast<int>(shape);
  }
}

// Most of it is the tube standing up straight again.
TEST_F(OverdriveTest, NothingIsHeardAfterTheTail) {
  for (OverdriveShape shape : kAll)
    for (float drive : {0.0f, 30.0f, 36.0f})
      for (float hz : {50.0f, 1000.0f}) {
        settings = {.shape = shape, .drive_db = drive, .tone_hz = 500.0f};
        auto sound = Sine(hz, 2.0f, 24000, 48000.0f);
        sound.resize(72000);
        const auto out = Play(sound);
        const auto end = 24000 + static_cast<std::ptrdiff_t>(Overdrive::tail_seconds() * 48000.0);
        EXPECT_LT(testing::Peak({out.begin() + end, out.end()}), Gain(-100.0f))
            << static_cast<int>(shape) << " " << drive << " " << hz;
      }
}

TEST_F(OverdriveTest, SaysHowHighTheSoundGoesIn) {
  Play(Sine(200.0f, 0.5f, 4800, 48000.0f));
  EXPECT_NEAR(peak, 0.5f, 1e-3f);
}

// It is what the picture shows.
TEST_F(OverdriveTest, TheCurveIsWhatASteadyToneGoesThrough) {
  for (OverdriveShape shape : kAll)
    for (float drive : {3.0f, 12.0f, 20.0f})
      for (float size : {0.2f, 0.9f}) {
        settings = {.shape = shape, .drive_db = drive};
        const auto out = Tone(400.0f, size);
        const auto in = Sine(400.0f, size, 4800, 48000.0f);
        const OverdriveCurve curve(shape, drive, size);
        float apart = 0.0f;
        for (size_t i = 0; i < 2400; ++i)
          apart = std::max(apart, std::abs(out[i + Overdrive::latency()] - curve.Played(in[i])));
        EXPECT_LT(apart, 0.03f) << static_cast<int>(shape) << " " << drive << " " << size;
      }
}

}  // namespace
}  // namespace audio
