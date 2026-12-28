#include "domains/media/libs/audio/plugin/effect.h"

#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <vector>

namespace audio {
namespace {

constexpr int kRate = 48000;
constexpr int kLate = 100;

// Doubles the left, halves the right, and keeps both for a while first.
class Lopsided final : public Effect {
 public:
  Lopsided() : Effect("Lopsided", {}, {{"Plain", {}}}) {
    setRateAndBufferSizeDetails(kRate, 512);  // As a host does first.
    prepareToPlay(kRate, 512);
  }
  juce::AudioProcessorEditor* createEditor() override { return nullptr; }

  int blocks = 0;

 private:
  int Prepare(float) override {
    Silence();
    return kLate;
  }
  void Silence() override { waiting_ = std::vector<std::array<float, 2>>(kLate); }
  void StartBlock() override { ++blocks; }
  void Process(float* left, float* right, int samples) override {
    for (int i = 0; i < samples; ++i) {
      EXPECT_TRUE(std::isfinite(left[i]) && std::isfinite(right[i]));
      waiting_.push_back({left[i], right[i]});
      left[i] = 2.0f * waiting_.front()[0];
      right[i] = 0.5f * waiting_.front()[1];
      waiting_.erase(waiting_.begin());
    }
  }

  std::vector<std::array<float, 2>> waiting_;
};

juce::AudioBuffer<float> Steady(float level, int samples, int channels = 2) {
  juce::AudioBuffer<float> audio(channels, samples);
  for (int c = 0; c < channels; ++c)
    juce::FloatVectorOperations::fill(audio.getWritePointer(c), level, samples);
  return audio;
}

class EffectTest : public ::testing::Test {
 protected:
  juce::AudioBuffer<float> Play(juce::AudioBuffer<float> audio, bool bypassed = false) {
    juce::MidiBuffer midi;
    bypassed ? effect.processBlockBypassed(audio, midi) : effect.processBlock(audio, midi);
    return audio;
  }

  const juce::ScopedJuceInitialiser_GUI juce_;
  Lopsided effect;
};

TEST_F(EffectTest, TellsTheHostHowLateItIs) {
  EXPECT_EQ(effect.getLatencySamples(), kLate);
  EXPECT_DOUBLE_EQ(effect.getTailLengthSeconds(), static_cast<double>(kLate) / kRate);
}

TEST_F(EffectTest, EachSideGoesThroughWhateverTheBlock) {
  const auto out = Play(Steady(0.25f, 1000));
  EXPECT_EQ(effect.blocks, 1);
  EXPECT_EQ(out.getMagnitude(0, kLate), 0.0f);
  for (int i = kLate; i < 1000; ++i) {
    ASSERT_EQ(out.getSample(0, i), 0.5f) << i;
    ASSERT_EQ(out.getSample(1, i), 0.125f) << i;
  }
}

TEST_F(EffectTest, MonoGoesThroughTheLeft) {
  const auto out = Play(Steady(0.25f, 1000, 1));
  EXPECT_EQ(out.getSample(0, 999), 0.5f);
}

TEST_F(EffectTest, TakesMonoOrStereoAndGivesTheSame) {
  using Set = juce::AudioChannelSet;
  const auto takes = [&](const Set& in, const Set& out) {
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add(in);
    layout.outputBuses.add(out);
    return effect.checkBusesLayoutSupported(layout);
  };
  EXPECT_TRUE(takes(Set::mono(), Set::mono()));
  EXPECT_TRUE(takes(Set::stereo(), Set::stereo()));
  EXPECT_FALSE(takes(Set::mono(), Set::stereo()));
  EXPECT_FALSE(takes(Set::stereo(), Set::mono()));
  EXPECT_FALSE(takes(Set::create5point1(), Set::create5point1()));
}

TEST_F(EffectTest, ABypassIsTheInputJustAsLate) {
  Play(Steady(0.0f, 1000), true);  // Fades.
  juce::AudioBuffer<float> in(2, 1000);
  for (int i = 0; i < 1000; ++i) {
    in.setSample(0, i, std::sin(0.1f * static_cast<float>(i)));
    in.setSample(1, i, std::cos(0.3f * static_cast<float>(i)));
  }
  const auto out = Play(in, true);
  for (int c = 0; c < 2; ++c)
    for (int i = kLate; i < 1000; ++i) ASSERT_EQ(out.getSample(c, i), in.getSample(c, i - kLate));
}

TEST_F(EffectTest, ABypassFadesInAndOut) {
  Play(Steady(0.25f, 1000));
  for (const bool bypassed : {true, false}) {
    const auto out = Play(Steady(0.25f, 1000), bypassed);
    const float from = bypassed ? 0.5f : 0.25f, to = bypassed ? 0.25f : 0.5f;
    EXPECT_NEAR(out.getSample(0, 0), from, 0.001f);
    for (int i = 1; i < 1000; ++i)
      ASSERT_LT(std::abs(out.getSample(0, i) - out.getSample(0, i - 1)), 0.001f) << i;
    EXPECT_EQ(out.getSample(0, 999), to);
  }
}

TEST_F(EffectTest, WhatIsNoNumberIsSilenceEvenInABypass) {
  auto in = Steady(0.25f, 1000);
  in.setSample(0, 500, std::numeric_limits<float>::quiet_NaN());
  in.setSample(1, 600, std::numeric_limits<float>::infinity());
  for (const bool bypassed : {false, true}) {
    Play(Steady(0.25f, 1000), bypassed);
    const auto out = Play(in, bypassed);
    EXPECT_EQ(out.getSample(0, 500 + kLate), 0.0f);
    EXPECT_EQ(out.getSample(1, 600 + kLate), 0.0f);
    EXPECT_GT(out.getSample(0, 501 + kLate), 0.0f);
  }
}

TEST_F(EffectTest, AResetForgetsTheInputToo) {
  Play(Steady(0.25f, 1000), true);
  effect.reset();
  EXPECT_EQ(Play(Steady(0.0f, 1000), true).getMagnitude(0, 1000), 0.0f);
}

}  // namespace
}  // namespace audio
