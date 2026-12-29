#include "domains/media/libs/audio/dsp/spectrum.h"

#include <gtest/gtest.h>

#include <atomic>
#include <cmath>
#include <complex>
#include <cstddef>
#include <limits>
#include <memory>
#include <numbers>
#include <random>
#include <thread>
#include <vector>

namespace audio {
namespace {

using Sound = std::vector<float>;

constexpr float kFrame = 1.0f / 30.0f;

Sound Sine(float hz, float level, float rate, size_t samples = Recent::kSize) {
  Sound sound(samples);
  for (size_t i = 0; i < samples; ++i)
    sound[i] = level * static_cast<float>(
                           std::sin(2.0 * std::numbers::pi * hz * static_cast<double>(i) / rate));
  return sound;
}

struct Watched {
  std::unique_ptr<Recent> recent = std::make_unique<Recent>();
  Spectrum spectrum;

  void Play(const Sound& left, const Sound& right) {
    recent->Add(left.data(), right.data(), static_cast<int>(left.size()));
  }
  // The highest point.
  size_t Top() const {
    size_t top = 0;
    for (size_t i = 0; i < Spectrum::kPoints; ++i)
      if (spectrum.db()[i] > spectrum.db()[top]) top = i;
    return top;
  }
};

TEST(RecentTest, IsTheNewestInOrder) {
  const auto recent = std::make_unique<Recent>();
  float next = 0.0f;
  std::vector<std::complex<float>> seen(100);
  for (int size : {1, 7, 300, 40'000, 5, 32'768, 90}) {
    Sound left(static_cast<size_t>(size)), right(left.size());
    for (size_t i = 0; i < left.size(); ++i) left[i] = ++next, right[i] = -next;
    const auto before = recent->count();
    recent->Add(left.data(), right.data(), size);
    EXPECT_NE(recent->count(), before);
    recent->Read(seen);
    for (size_t i = 0; i < seen.size(); ++i) {
      const float expected = std::max(0.0f, next - 99.0f + static_cast<float>(i));
      ASSERT_EQ(seen[i], std::complex(expected, expected == 0.0f ? 0.0f : -expected)) << size;
    }
  }
  const float mono = 5.0f;
  recent->Add(&mono, nullptr, 1);
  recent->Read(seen);
  EXPECT_EQ(seen.back(), std::complex(5.0f, 5.0f));
}

// For the thread sanitizer.
TEST(RecentTest, CanBeReadWhileMoreIsAdded) {
  const auto recent = std::make_unique<Recent>();
  std::atomic<bool> done = false;
  std::thread audio([&] {
    const Sound sound(64, 0.5f);
    for (int i = 0; i < 2000; ++i) recent->Add(sound.data(), sound.data(), 64);
    done = true;
  });
  Spectrum spectrum;
  do {
    spectrum.Update(*recent, 48000.0f, kFrame);
  } while (!done);
  audio.join();
  for (float db : spectrum.db()) EXPECT_TRUE(std::isfinite(db));
}

TEST(FourierTest, IsTheSumItStandsFor) {
  std::mt19937 random(1);
  std::normal_distribution<float> normal;
  for (size_t size : {1u, 2u, 8u, 64u}) {
    std::vector<std::complex<float>> sound(size);
    for (auto& s : sound) s = {normal(random), normal(random)};
    auto turned = sound;
    Fourier(turned);
    for (size_t k = 0; k < size; ++k) {
      std::complex<double> sum = 0.0;
      for (size_t i = 0; i < size; ++i)
        sum += std::complex<double>(sound[i]) *
               std::polar(1.0, -2.0 * std::numbers::pi * static_cast<double>(i * k) /
                                   static_cast<double>(size));
      EXPECT_NEAR(std::abs(sum - std::complex<double>(turned[k])), 0.0, 1e-5) << size << " " << k;
    }
  }
}

TEST(SpectrumTest, CoversWhatCanBeHeard) {
  EXPECT_FLOAT_EQ(Spectrum::Hz(0), 20.0f);
  EXPECT_FLOAT_EQ(Spectrum::Hz(12), 40.0f);
  EXPECT_GE(Spectrum::Hz(Spectrum::kPoints - 1), 20000.0f);
}

TEST(SpectrumTest, AToneIsAsHighAsItIsLoudWhereItIs) {
  for (float rate : {44100.0f, 48000.0f, 96000.0f, 192000.0f})
    for (size_t point : {12u, 40u, 72u, 110u})
      for (float db : {0.0f, -30.0f}) {
        Watched watched;
        const auto tone = Sine(Spectrum::Hz(point), std::pow(10.0f, db / 20.0f), rate);
        watched.Play(tone, tone);
        EXPECT_TRUE(watched.spectrum.Update(*watched.recent, rate, kFrame));
        EXPECT_NEAR(watched.spectrum.db()[point], db, 0.6f) << rate << " " << point;
        EXPECT_NEAR(static_cast<float>(watched.Top()), static_cast<float>(point),
                    point < 20 ? 2.0f : 1.0f);
        // And two octaves off there is next to nothing.
        EXPECT_LT(watched.spectrum.db()[point < 60 ? point + 24 : point - 24], db - 35.0f)
            << rate << " " << point;
      }
}

// So that what is only at the sides, which cancels in a sum, shows.
TEST(SpectrumTest, BothSidesCount) {
  const auto tone = Sine(Spectrum::Hz(60), 1.0f, 48000.0f);
  Sound turned = tone;
  for (float& s : turned) s = -s;
  Watched opposite, one;
  opposite.Play(tone, turned);
  opposite.spectrum.Update(*opposite.recent, 48000.0f, kFrame);
  EXPECT_NEAR(opposite.spectrum.db()[60], 0.0f, 0.3f);
  one.Play(Sound(tone.size()), tone);
  one.spectrum.Update(*one.recent, 48000.0f, kFrame);
  EXPECT_NEAR(one.spectrum.db()[60], -3.0f, 0.3f);
}

TEST(SpectrumTest, PinkNoiseIsFlat) {
  std::mt19937 random(1);
  std::normal_distribution<float> normal(0.0f, 0.05f);
  // Each octave has as much as the next, from filters that are half as fast each time.
  constexpr size_t kLength = 60 * 8192;
  Sound pink(kLength);
  double a = 0.0, b = 0.0, c = 0.0;
  for (float& s : pink) {
    const double white = normal(random);
    a = 0.99765 * a + white * 0.0990460;
    b = 0.96300 * b + white * 0.2965164;
    c = 0.57000 * c + white * 1.0526913;
    s = static_cast<float>(a + b + c + white * 0.1848);
  }
  std::vector<double> power(Spectrum::kPoints);
  for (size_t at = 0; at < kLength; at += 8192) {
    Watched watched;
    watched.Play({pink.begin() + static_cast<std::ptrdiff_t>(at),
                  pink.begin() + static_cast<std::ptrdiff_t>(at + 8192)},
                 Sound(8192));
    watched.spectrum.Update(*watched.recent, 48000.0f, kFrame);
    for (size_t i = 0; i < power.size(); ++i)
      power[i] += std::pow(10.0, watched.spectrum.db()[i] / 10.0);
  }
  for (size_t i = 0; i < power.size(); ++i)
    if (Spectrum::Hz(i) > 200.0f && Spectrum::Hz(i) < 15000.0f)
      EXPECT_NEAR(10.0 * std::log10(power[i] / power[60]), 0.0, 2.0) << Spectrum::Hz(i);
}

TEST(SpectrumTest, RisesAtOnceAndFallsSlowly) {
  Watched watched;
  const auto tone = Sine(Spectrum::Hz(60), 1.0f, 48000.0f);
  watched.Play(tone, tone);
  watched.spectrum.Update(*watched.recent, 48000.0f, kFrame);
  const float top = watched.spectrum.db()[60];
  const Sound silence(Recent::kSize);
  watched.Play(silence, silence);
  watched.spectrum.Update(*watched.recent, 48000.0f, 0.5f);
  EXPECT_NEAR(watched.spectrum.db()[60], top - 0.5f * Spectrum::kFallDb, 0.01f);
  for (int i = 0; i < 10; ++i) {
    watched.Play(silence, silence);
    watched.spectrum.Update(*watched.recent, 48000.0f, 0.5f);
  }
  for (float db : watched.spectrum.db()) EXPECT_EQ(db, Spectrum::kFloorDb);
  EXPECT_FALSE(watched.spectrum.Update(*watched.recent, 48000.0f, kFrame)) << "Nothing to draw";
}

TEST(SpectrumTest, FallsAsFastInAnyBlocks) {
  for (int frames : {1, 2, 3, 5}) {
    Watched watched;
    const auto tone = Sine(Spectrum::Hz(60), 1.0f, 48000.0f);
    watched.Play(tone, tone);
    watched.spectrum.Update(*watched.recent, 48000.0f, kFrame);
    const float top = watched.spectrum.db()[60];
    const Sound silence(Recent::kSize);
    for (int i = 1; i <= 30; ++i) {
      if (i % frames == 0) watched.Play(silence, silence);
      watched.spectrum.Update(*watched.recent, 48000.0f, kFrame);
    }
    EXPECT_NEAR(watched.spectrum.db()[60], top - Spectrum::kFallDb, 0.1f) << frames;
  }
}

// Some hosts stop calling when the song does, and others call seldom, with a lot.
TEST(SpectrumTest, FallsOnceNothingComesAnyMore) {
  Watched watched;
  const auto tone = Sine(Spectrum::Hz(60), 1.0f, 48000.0f);
  watched.Play(tone, tone);
  watched.spectrum.Update(*watched.recent, 48000.0f, kFrame);
  const float top = watched.spectrum.db()[60];
  for (int i = 0; i < 4; ++i) watched.spectrum.Update(*watched.recent, 48000.0f, kFrame);
  EXPECT_EQ(watched.spectrum.db()[60], top);
  for (int i = 0; i < 150; ++i) watched.spectrum.Update(*watched.recent, 48000.0f, kFrame);
  EXPECT_EQ(watched.spectrum.db()[60], Spectrum::kFloorDb);
}

TEST(SpectrumTest, IsNoDifferentForNotBeingLookedAt) {
  const auto recent = std::make_unique<Recent>();
  const auto sound = Sine(1000.0f, 0.5f, 48000.0f);
  for (int stopped : {0, 3, 30, 90}) {
    Spectrum seen, unseen;
    recent->Add(sound.data(), sound.data(), static_cast<int>(sound.size()));
    seen.Update(*recent, 48000.0f, kFrame);
    unseen.Update(*recent, 48000.0f, kFrame, false);
    EXPECT_EQ(unseen.db(), Spectrum().db()) << "Nobody looked";
    for (int i = 0; i < stopped; ++i) {
      seen.Update(*recent, 48000.0f, kFrame);
      unseen.Update(*recent, 48000.0f, kFrame, false);
    }
    seen.Update(*recent, 48000.0f, kFrame);
    unseen.Update(*recent, 48000.0f, kFrame);
    for (size_t i = 0; i < Spectrum::kPoints; ++i)
      EXPECT_NEAR(unseen.db()[i], seen.db()[i], 0.001f) << stopped << " at " << Spectrum::Hz(i);
  }
}

TEST(SpectrumTest, IsFiniteWhateverPlays) {
  for (float bad : {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(),
                    1e38f, 0.0f}) {
    Watched watched;
    watched.Play(Sound(Recent::kSize, bad), Sound(Recent::kSize, bad));
    for (float rate : {8000.0f, 48000.0f, 384000.0f}) {
      watched.spectrum.Update(*watched.recent, rate, kFrame);
      for (float db : watched.spectrum.db()) {
        EXPECT_TRUE(std::isfinite(db));
        EXPECT_GE(db, Spectrum::kFloorDb);
      }
    }
  }
}

}  // namespace
}  // namespace audio
