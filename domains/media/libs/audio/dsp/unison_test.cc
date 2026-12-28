#include "domains/media/libs/audio/dsp/unison.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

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

std::vector<float> Fresh(float seconds, Wave wave, int copies, float cents, int place = 0) {
  Unison unison;
  unison.Reset(place);
  return Play(unison, seconds, wave, copies, cents);
}

float Dot(const std::vector<float>& a, const std::vector<float>& b) {
  double sum = 0;
  for (size_t i = 0; i < a.size(); ++i) sum += static_cast<double>(a[i] * b[i]);
  return static_cast<float>(sum / static_cast<double>(a.size()));
}

float Power(const std::vector<float>& a) { return Dot(a, a); }

TEST(UnisonTest, OneCopyIsABareOscillatorWhateverTheDetune) {
  for (int place : {0, 1}) {
    Oscillator bare;
    for (float sample : Fresh(0.1f, Wave::kPulse, 1, 50.0f, place))
      ASSERT_EQ(sample, bare.Next(Wave::kPulse, kHz / kRate, 0.7f)) << place;
  }
}

TEST(UnisonTest, TheOutermostCopiesAreAsFarOutAsAskedEachWay) {
  for (int copies = 2; copies <= Unison::kMost; ++copies) {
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

TEST(UnisonTest, TheStartIsNoLouderThanTheRest) {
  for (int copies : {3, 5, 7}) {
    const auto out = Fresh(4.0f, Wave::kSaw, copies, 25.0f);
    const std::vector<float> start(out.begin(), out.begin() + static_cast<int>(kRate / 50));
    EXPECT_LT(Power(start), 1.5f * Power(out)) << copies;
  }
}

TEST(UnisonTest, ItIsAboutAsLoudHoweverManyThereAre) {
  const float one = Power(Fresh(4.0f, Wave::kSaw, 1, 25.0f));
  for (int copies = 2; copies <= Unison::kMost; ++copies)
    EXPECT_NEAR(Power(Fresh(4.0f, Wave::kSaw, copies, 25.0f)) / one, 1.0f, 0.2f) << copies;
}

TEST(UnisonTest, TwoSideBySideAreNotTheSame) {
  for (int copies : {2, 3, 5, 7}) {
    const auto left = Fresh(4.0f, Wave::kSaw, copies, 25.0f, 0);
    const auto right = Fresh(4.0f, Wave::kSaw, copies, 25.0f, 1);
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
  for (int from = 1; from <= Unison::kMost; ++from) {
    for (int to = 1; to <= Unison::kMost; ++to) {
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
