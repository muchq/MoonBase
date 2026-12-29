#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <array>
#include <cmath>

#include "domains/media/apps/toasty/parameters.h"
#include "domains/media/libs/audio/testing/plugin_test.h"

namespace toasty {
namespace {

using audio::testing::kRate;
constexpr int kLength = 24000;

class ToastyTest : public audio::testing::PluginTest {
 protected:
  void Set(const juce::String& id, float value) {
    auto& parameter = Parameter(id);
    parameter.setValueNotifyingHost(parameter.convertTo0to1(value));
  }

  // The size of the last half of a tone, on the left.
  float Play(float hz, float level = 0.25f) {
    juce::AudioBuffer<float> audio(2, kLength);
    for (int i = 0; i < kLength; ++i)
      for (int c = 0; c < 2; ++c)
        audio.setSample(c, i,
                        level * static_cast<float>(std::sin(juce::MathConstants<double>::twoPi *
                                                            static_cast<double>(hz) * i / kRate)));
    juce::MidiBuffer midi;
    plugin->reset();
    plugin->processBlock(audio, midi);
    peak = audio.getMagnitude(0, kLength / 2, kLength / 2);
    return audio.getRMSLevel(0, kLength / 2, kLength / 2);
  }

  float peak = 0.0f;
};

TEST_F(ToastyTest, TellsTheHostHowLateItIs) {
  EXPECT_EQ(plugin->getLatencySamples(), audio::Overdrive::latency());
}

// Or a host that stops there cuts it off.
TEST_F(ToastyTest, TheHostKnowsHowLongItRingsOn) {
  dynamic_cast<juce::AudioParameterChoice&>(Parameter(id::kShape)) = 1;
  Set(id::kDrive, 30.0f);
  Play(1000.0f, 0.5f);
  juce::AudioBuffer<float> after(2, kRate);
  after.clear();
  juce::MidiBuffer midi;
  plugin->processBlock(after, midi);
  EXPECT_GT(after.getMagnitude(kRate / 100, 1), 0.05f);
  const int tail = juce::roundToInt(plugin->getTailLengthSeconds() * kRate);
  EXPECT_LT(after.getMagnitude(tail, kRate - tail), 1e-5f);
}

TEST_F(ToastyTest, DriveFlattensTheWaveWithoutMakingItLouder) {
  Set(id::kDrive, 0.0f);
  const float before = Play(200.0f);
  EXPECT_GT(peak / before, 1.38f);
  Set(id::kDrive, 36.0f);
  EXPECT_NEAR(Play(200.0f) / before, 1.0f, 0.03f);
  EXPECT_LT(peak / before, 1.25f);
}

TEST_F(ToastyTest, EachShapeIsTheOneItSays) {
  Set(id::kDrive, 12.0f);
  float peaks[audio::kOverdriveShapes];
  for (size_t i = 0; i < audio::kOverdriveShapes; ++i) {
    dynamic_cast<juce::AudioParameterChoice&>(Parameter(id::kShape)) = static_cast<int>(i);
    const float quiet = Play(200.0f, 0.2f);
    peaks[i] = peak / quiet;
  }
  const auto [tape, tube, clip, fold] = std::to_array(peaks);
  EXPECT_NEAR(clip, std::sqrt(2.0f), 0.01f) << "Under its top, it is left alone";
  EXPECT_LT(tape, clip - 0.05f);
  EXPECT_GT(tube, tape + 0.05f) << "Higher on one side";
  EXPECT_LT(fold, clip - 0.01f);
  EXPECT_EQ(Parameter(id::kShape).getAllValueStrings().joinIntoString(" "), "Tape Tube Clip Fold");
}

TEST_F(ToastyTest, OutputAndMixDoAsTheySay) {
  const float before = Play(200.0f);
  Set(id::kOutput, -12.0f);
  EXPECT_NEAR(juce::Decibels::gainToDecibels(Play(200.0f) / before), -12.0f, 0.02f);
  Set(id::kOutput, 0.0f);
  Set(id::kDrive, 36.0f);
  Set(id::kMix, 0.0f);
  EXPECT_NEAR(peak = Play(200.0f), 0.25f / std::sqrt(2.0f), 1e-4f);
}

TEST_F(ToastyTest, ToneAtTheTopIsOutOfTheWay) {
  EXPECT_EQ(Parameter(id::kTone).getCurrentValueAsText(), "Open");
  Set(id::kDrive, 0.0f);
  const float open = Play(15000.0f, 0.05f);
  EXPECT_NEAR(open / Play(200.0f, 0.05f), 1.0f, 0.02f);
  Set(id::kTone, 5000.0f);
  EXPECT_EQ(Parameter(id::kTone).getCurrentValueAsText(), "5.00 kHz");
  EXPECT_LT(Play(15000.0f, 0.05f), 0.15f * open);
  auto& tone = Parameter(id::kTone);
  EXPECT_EQ(tone.getValueForText("open"), 1.0f);
}

TEST_F(ToastyTest, NoPresetIsMuchLouderOrQuieter) {
  const float in = 0.25f / std::sqrt(2.0f);
  for (const auto& sound : FactorySounds()) {
    for (auto* parameter : plugin->getParameters())
      parameter->setValueNotifyingHost(parameter->getDefaultValue());
    for (const auto& [id, value] : sound.settings) Set(id, value);
    EXPECT_NEAR(juce::Decibels::gainToDecibels(Play(200.0f) / in), 0.0f, 1.5f) << sound.name;
  }
}

}  // namespace
}  // namespace toasty
