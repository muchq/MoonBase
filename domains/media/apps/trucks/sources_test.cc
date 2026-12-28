#include "domains/media/apps/trucks/sources.h"

#include <gtest/gtest.h>

#include <cmath>
#include <numeric>
#include <vector>

#include "domains/media/libs/audio/testing/signal.h"

namespace trucks {
namespace {

using audio::testing::Tone;
constexpr float kRate = 48000.0f;

struct Played {
  std::vector<float> middle, side;
};

Played Grain(float rate, float colour, float seconds, float sample_rate = kRate) {
  Grains grains;
  Random random;
  Played played;
  for (int i = 0; i < static_cast<int>(seconds * sample_rate); ++i) {
    const Wide next = grains.Next(rate, colour, sample_rate, random);
    played.middle.push_back(next.middle);
    played.side.push_back(next.side);
  }
  return played;
}

float Dot(const std::vector<float>& a, const std::vector<float>& b) {
  return std::inner_product(a.begin(), a.end(), b.begin(), 0.0f) / static_cast<float>(a.size());
}
float Rms(const std::vector<float>& a) { return std::sqrt(Dot(a, a)); }

// How much of a sound is in steps from one sample to the next, which is more the
// brighter it is.
float Brightness(const std::vector<float>& a) {
  float sum = 0.0f;
  for (size_t i = 1; i < a.size(); ++i) sum += (a[i] - a[i - 1]) * (a[i] - a[i - 1]);
  return std::sqrt(sum / static_cast<float>(a.size())) / Rms(a);
}

// How much of a sound is below about 1 kHz.
float Lows(const std::vector<float>& a) {
  float low = 0.0f;
  std::vector<float> lows;
  for (float sample : a) lows.push_back(low += 0.12f * (sample - low));
  return Rms(lows) / Rms(a);
}

std::vector<float> Waits(const std::vector<float>& grains, float sample_rate = kRate) {
  std::vector<float> waits;
  int since = 0;
  for (float sample : grains) {
    ++since;
    if (sample == 0.0f) continue;
    waits.push_back(static_cast<float>(since) / sample_rate);
    since = 0;
  }
  return waits;
}

TEST(GrainsTest, AreSolidNoiseAtTheTop) {
  const auto noise = Grain(kSolid, 0.0f, 1.0f).middle;
  int still = 0;
  for (float sample : noise) still += sample == 0.0f;
  EXPECT_LT(still, 5);
  EXPECT_NEAR(Brightness(noise), std::sqrt(2.0f), 0.02f);  // As white noise has it.
}

TEST(GrainsTest, ComeAsOftenAsAskedAtAnySampleRate) {
  for (float sample_rate : {44100.0f, 48000.0f, 96000.0f})
    for (float rate : {100.0f, 2000.0f})
      EXPECT_NEAR(static_cast<float>(Waits(Grain(rate, 0.0f, 20.0f, sample_rate).middle).size()),
                  20.0f * rate, 4.0f * std::sqrt(20.0f * rate))
          << sample_rate;
}

// So that they stay as far under the metal as they were.
TEST(GrainsTest, AreAsLoudAtAnySampleRate) {
  // Of what is under 2 kHz.
  const auto loud = [](float rate, float colour, float sample_rate) {
    std::vector<float> heard;
    float low = 0.0f;
    for (float sample : Grain(rate, colour, 2.0f, sample_rate).middle)
      heard.push_back(low += (1.0f - std::exp(-12566.0f / sample_rate)) * (sample - low));
    return Rms(heard);
  };
  for (float rate : {200.0f, 4000.0f, kSolid})
    for (float colour : {-1.0f, 0.0f, 1.0f}) {
      const float usual = loud(rate, colour, kRate);
      for (float sample_rate : {44100.0f, 96000.0f, 192000.0f})
        EXPECT_NEAR(20.0f * std::log10(loud(rate, colour, sample_rate) / usual), 0.0f, 1.0f)
            << rate << " " << colour << " " << sample_rate;
    }
}

// A chance that is the same at any moment, as Cook found for a maraca's beans, makes waits
// that are exponential: as spread out as they are long, with one over e longer than that.
TEST(GrainsTest, ComeAtRandom) {
  const auto waits = Waits(Grain(200.0f, 0.0f, 60.0f).middle);
  const float mean =
      std::accumulate(waits.begin(), waits.end(), 0.0f) / static_cast<float>(waits.size());
  float spread = 0.0f, longer = 0.0f;
  for (float wait : waits) {
    spread += (wait - mean) * (wait - mean);
    longer += wait > mean ? 1.0f : 0.0f;
  }
  const auto count = static_cast<float>(waits.size());
  EXPECT_NEAR(std::sqrt(spread / count), mean, 0.05f * mean);
  EXPECT_NEAR(longer / count, std::exp(-1.0f), 0.02f);
}

// Thinner is a little quieter, but not by as much as there is less of it.
TEST(GrainsTest, StayAudibleAsTheyThinOut) {
  const float solid = Rms(Grain(kSolid, 0.0f, 5.0f).middle);
  const float thin = Rms(Grain(50.0f, 0.0f, 5.0f).middle);
  EXPECT_LT(thin, solid);
  EXPECT_GT(thin, 0.2f * solid);
}

TEST(GrainsTest, ColourGoesFromDarkToBrightAndIsAboutAsLoud) {
  float last = 2.0f;
  const float plain = Rms(Grain(kSolid, 0.0f, 2.0f).middle);
  for (float colour : {-1.0f, -0.5f, 0.0f, 0.5f, 1.0f}) {
    const auto noise = Grain(kSolid, colour, 2.0f).middle;
    EXPECT_LT(Lows(noise), 0.85f * last) << colour;
    last = Lows(noise);
    EXPECT_NEAR(20.0f * std::log10(Rms(noise) / plain), 0.0f, 4.0f) << colour;
  }
}

TEST(GrainsTest, TheSidesHaveNothingInCommon) {
  const auto [middle, side] = Grain(kSolid, 0.0f, 2.0f);
  EXPECT_NEAR(Rms(side), Rms(middle), 0.02f);
  EXPECT_LT(std::abs(Dot(middle, side)), 0.02f * Dot(middle, middle));
}

std::vector<float> Clang(Metal metal, float ratio, float sample_rate = kRate) {
  Cluster cluster;
  Random random;
  cluster.Scatter(random);
  std::vector<float> out(static_cast<size_t>(sample_rate));
  for (float& sample : out) sample = cluster.Next(metal, ratio, sample_rate).middle;
  return out;
}

// Of a square wave this many share the room with.
float Square(size_t count) { return 4.0f / 3.14159f / std::sqrt(static_cast<float>(count)); }

TEST(ClusterTest, HasTheFrequenciesOfTheMachines) {
  for (float sample_rate : {44100.0f, 96000.0f}) {
    for (float hz : {205.3f, 304.4f, 369.6f, 522.7f, 540.0f, 800.0f}) {
      EXPECT_NEAR(Tone(Clang(Metal::k808, 1.0f, sample_rate), hz, sample_rate), Square(6), 0.02f)
          << hz;
      EXPECT_LT(Tone(Clang(Metal::k606, 1.0f, sample_rate), hz, sample_rate), 0.02f) << hz;
    }
    for (float hz : {246.4f, 308.0f, 367.0f, 418.2f, 440.4f, 627.2f})
      EXPECT_NEAR(Tone(Clang(Metal::k606, 1.0f, sample_rate), hz, sample_rate), Square(6), 0.02f)
          << hz;
  }
}

TEST(ClusterTest, TheCowbellIsTheLastTwoOfThe808) {
  const auto bell = Clang(Metal::kBell, 1.0f);
  EXPECT_NEAR(Tone(bell, 540.0f, kRate), Square(2), 0.02f);
  EXPECT_NEAR(Tone(bell, 800.0f, kRate), Square(2), 0.02f);
  EXPECT_LT(Tone(bell, 205.3f, kRate), 0.02f);
}

// Two that multiply each other leave their sum and their difference, and not themselves.
TEST(ClusterTest, ARingHasTheSumsAndDifferencesOfItsPairs) {
  const auto ring = Clang(Metal::kRing, 1.0f);
  EXPECT_GT(Tone(ring, 369.6f - 205.3f, kRate), 0.2f);
  EXPECT_GT(Tone(ring, 369.6f + 205.3f, kRate), 0.2f);
  for (float hz : {522.7f - 304.4f, 522.7f + 304.4f, 800.0f - 540.0f, 800.0f + 540.0f})
    EXPECT_GT(Tone(ring, hz, kRate), 0.2f) << hz;
  EXPECT_LT(Tone(ring, 369.6f, kRate), 0.03f);
}

TEST(ClusterTest, SpeedsUpAsOne) {
  const auto faster = Clang(Metal::k808, 2.0f);
  for (float hz : {205.3f, 304.4f, 369.6f, 522.7f, 540.0f, 800.0f})
    EXPECT_NEAR(Tone(faster, 2.0f * hz, kRate), Square(6), 0.02f) << hz;
}

}  // namespace
}  // namespace trucks
