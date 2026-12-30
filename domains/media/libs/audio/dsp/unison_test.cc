#include "domains/media/libs/audio/dsp/unison.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

#include "domains/media/libs/audio/dsp/copies.h"
#include "domains/media/libs/audio/testing/signal.h"

namespace audio {
namespace {

using testing::LargestStep;
using testing::Peak;

constexpr float kRate = 48000.0f;
constexpr float kHz = 440.0f;
constexpr float kSmoothing = 0.005f;

std::vector<float> Play(Unison& unison, float seconds, Wave wave, int copies, float cents) {
  std::vector<float> out(static_cast<size_t>(seconds * kRate));
  for (float& sample : out)
    sample = unison.Next(wave, kHz / kRate, 0.7f, copies, cents, kSmoothing);
  return out;
}

std::vector<float> Fresh(float seconds, Wave wave, int copies, float cents, bool mirrored = false) {
  Unison unison;
  unison.Reset(mirrored);
  return Play(unison, seconds, wave, copies, cents);
}

float Dot(const std::vector<float>& a, const std::vector<float>& b) {
  double sum = 0;
  for (size_t i = 0; i < a.size(); ++i) sum += static_cast<double>(a[i] * b[i]);
  return static_cast<float>(sum / static_cast<double>(a.size()));
}

float Power(const std::vector<float>& a) { return Dot(a, a); }

TEST(UnisonTest, OneCopyIsABareOscillatorWhateverTheDetune) {
  for (bool mirrored : {false, true}) {
    Oscillator bare;
    for (float sample : Fresh(0.1f, Wave::kPulse, 1, 50.0f, mirrored))
      ASSERT_EQ(sample, bare.Next(Wave::kPulse, kHz / kRate, 0.7f)) << mirrored;
  }
}

TEST(UnisonTest, TheOutermostCopiesAreAsFarOutAsAskedEachWay) {
  for (int copies = 2; copies <= kMostCopies; ++copies) {
    const auto out = Fresh(1.0f, Wave::kSine, copies, 50.0f);
    const auto at = [&](float cents) {
      return testing::Tone(out, kHz * std::exp2(cents / 1200.0f), kRate);
    };
    const float each = 1.0f / std::sqrt(static_cast<float>(copies));
    for (float side : {-1.0f, 1.0f}) {
      EXPECT_NEAR(at(side * 50.0f), each, 0.15f * each) << copies;
      EXPECT_LT(at(side * 62.0f), 0.05f * each) << copies;
    }
    if (copies % 2 == 1) {
      EXPECT_NEAR(at(5.0f), each, 0.15f * each) << copies;
    }
  }
}

// Evenly spaced, their beating would come round at once, like an LFO.
TEST(UnisonTest, TheBeatingDoesNotRepeat) {
  constexpr int kMoment = static_cast<int>(kRate / 100);
  for (int copies : {4, 5, 6, 7}) {
    const auto out = Fresh(16.0f, Wave::kSaw, copies, 25.0f);
    const float usual = Power(out);
    std::vector<float> loudness;  // Every 10 ms, from the usual.
    for (auto at = out.begin(); out.end() - at >= kMoment; at += kMoment)
      loudness.push_back(Power({at, at + kMoment}) - usual);
    const auto half = static_cast<std::ptrdiff_t>(loudness.size() / 2);
    const std::vector<float> first(loudness.begin(), loudness.begin() + half);
    float most = 0.0f;
    for (std::ptrdiff_t later = 20; later < 200; ++later) {
      const std::vector<float> then(loudness.begin() + later, loudness.begin() + later + half);
      most = std::max(most, Dot(first, then) / std::sqrt(Power(first) * Power(then)));
    }
    EXPECT_LT(most, 0.9f) << copies;
  }
}

TEST(UnisonTest, DetuneIsInTuneAtItsWidest) {
  const auto out = Fresh(2.0f, Wave::kSine, 2, 100.0f);
  for (float side : {-1.0f, 1.0f}) {
    float loudest = 0.0f, where = 0.0f;
    for (float cents = 90.0f; cents < 110.0f; cents += 0.25f) {
      const float tone = testing::Tone(out, kHz * std::exp2(side * cents / 1200.0f), kRate);
      if (tone > loudest) where = cents;
      loudest = std::max(loudest, tone);
    }
    EXPECT_NEAR(where, 100.0f, 0.3f) << side;
  }
}

// Before they drift apart, and for ever without detune, where they start decides how
// much they cancel out.
TEST(UnisonTest, TheStartIsAboutAsLoudAsTheRest) {
  for (Wave wave : {Wave::kSaw, Wave::kPulse, Wave::kTriangle, Wave::kSine}) {
    const float one = Power(Fresh(0.1f, wave, 1, 0.0f));
    for (int copies = 2; copies <= kMostCopies; ++copies)
      for (bool mirrored : {false, true})
        EXPECT_NEAR(10.0f * std::log10(Power(Fresh(0.1f, wave, copies, 0.0f, mirrored)) / one),
                    0.0f, 1.0f)
            << static_cast<int>(wave) << " x" << copies << mirrored;
  }
}

TEST(UnisonTest, ItIsAboutAsLoudHoweverManyThereAre) {
  const float one = Power(Fresh(4.0f, Wave::kSaw, 1, 25.0f));
  for (int copies = 2; copies <= kMostCopies; ++copies)
    EXPECT_NEAR(Power(Fresh(4.0f, Wave::kSaw, copies, 25.0f)) / one, 1.0f, 0.2f) << copies;
}

TEST(UnisonTest, TwoSideBySideAreNotTheSame) {
  for (int copies : {2, 3, 5, 7}) {
    const auto left = Fresh(4.0f, Wave::kSaw, copies, 25.0f, false);
    const auto right = Fresh(4.0f, Wave::kSaw, copies, 25.0f, true);
    EXPECT_LT(Dot(left, right) / std::sqrt(Power(left) * Power(right)), 0.5f) << copies;
  }
}

TEST(UnisonTest, EveryNoteStartsTheSame) {
  Unison unison;
  unison.Reset();
  const auto first = Play(unison, 0.1f, Wave::kSaw, 7, 25.0f);
  Play(unison, 0.0123f, Wave::kPulse, 3, 80.0f);
  unison.Reset();
  EXPECT_EQ(Play(unison, 0.1f, Wave::kSaw, 7, 25.0f), first);
}

TEST(UnisonTest, ChangingHowManyDoesNotClick) {
  for (int from = 1; from <= kMostCopies; ++from) {
    for (int to = 1; to <= kMostCopies; ++to) {
      Unison unison;
      unison.Reset();
      Play(unison, 0.3f, Wave::kSine, from, 25.0f);
      auto out = Play(unison, 0.01f, Wave::kSine, from, 25.0f);
      const auto more = Play(unison, 0.3f, Wave::kSine, to, 25.0f);
      out.insert(out.end(), more.begin(), more.end());
      // As steep as all of them in step would be.
      const float steepest = std::sqrt(static_cast<float>(std::max(from, to))) * 0.0576f * 1.05f;
      EXPECT_LT(LargestStep(out), steepest) << from << " to " << to;
    }
  }
}

}  // namespace
}  // namespace audio
