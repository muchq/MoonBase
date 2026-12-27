#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>
#include <memory>

#include "domains/media/apps/polymoon/factory_sounds.h"
#include "domains/media/apps/polymoon/parameters.h"
#include "domains/media/libs/audio/presets/presets.h"
#include "domains/media/libs/audio/testing/plugin_test.h"

namespace polymoon {
namespace {

using ProcessorTest = audio::testing::PluginTest;
constexpr int kRate = audio::testing::kRate;

juce::MidiBuffer Chord() {
  juce::MidiBuffer midi;
  for (int note : {48, 55, 64, 71})
    midi.addEvent(juce::MidiMessage::noteOn(1, note, juce::uint8{100}), 0);
  return midi;
}

// Every knob reaches the engine, and only its own part of it.
TEST(ParametersTest, EachParameterChangesThePatch) {
  const juce::ScopedJuceInitialiser_GUI juce;
  juce::AudioProcessorGraph host;
  juce::AudioProcessorValueTreeState state(host, nullptr, "Polymoon", CreateParameters());
  const PatchReader reader(state);
  const Patch initial = reader.Read();
  for (auto* parameter : host.getParameters()) {
    const float before = parameter->getValue();
    parameter->setValueNotifyingHost(before > 0.5f ? 0.0f : 1.0f);
    EXPECT_NE(reader.Read(), initial) << parameter->getName(64);
    parameter->setValueNotifyingHost(before);
    EXPECT_EQ(reader.Read(), initial) << parameter->getName(64);
  }
}

TEST(ParametersTest, EveryFilterIsTheOneItIsCalled) {
  const juce::ScopedJuceInitialiser_GUI juce;
  juce::AudioProcessorGraph host;
  juce::AudioProcessorValueTreeState state(host, nullptr, "Polymoon", CreateParameters());
  const PatchReader reader(state);
  const auto set = [&](const char* id, const char* name) {
    auto& parameter = *state.getParameter(id);
    parameter.setValueNotifyingHost(parameter.getValueForText(name));
    EXPECT_EQ(parameter.getCurrentValueAsText(), name);
    return reader.Read();
  };
  using enum FilterType;
  for (const auto& [name, type] : {std::pair{"High-pass", kHighPass},
                                   {"Band-pass", kBandPass},
                                   {"Notch", kNotch},
                                   {"Low-pass", kLowPass}})
    EXPECT_EQ(set(id::kFilterType, name).filter_type, type) << name;
  using enum FilterSlope;
  for (const auto& [name, slope] :
       {std::pair{"24 dB/oct", k24}, {"48 dB/oct", k48}, {"12 dB/oct", k12}})
    EXPECT_EQ(set(id::kFilterSlope, name).filter_slope, slope) << name;
}

TEST_F(ProcessorTest, AChordIsWideAndMonoStillHasAllOfIt) {
  const auto stereo = Render(kRate, Chord());
  float apart = 0.0f;
  for (int i = 0; i < stereo.getNumSamples(); ++i)
    apart = std::max(apart, std::abs(stereo.getSample(0, i) - stereo.getSample(1, i)));
  EXPECT_GT(apart, 0.05f);

  juce::AudioProcessor::BusesLayout mono;
  mono.outputBuses.add(juce::AudioChannelSet::mono());
  ASSERT_TRUE(plugin->setBusesLayout(mono));
  plugin->prepareToPlay(kRate, 512);
  juce::AudioBuffer<float> one(1, kRate);
  auto midi = Chord();
  plugin->processBlock(one, midi);
  EXPECT_GT(one.getRMSLevel(0, 0, kRate),
            0.8f * std::min(stereo.getRMSLevel(0, 0, kRate), stereo.getRMSLevel(1, 0, kRate)));
}

class SoundsTest : public ProcessorTest {
 protected:
  void LoadSound(const juce::String& name) {
    for (const auto& preset : presets.All()) {
      if (preset.name != name) continue;
      ASSERT_TRUE(presets.Load(preset));
      juce::MemoryBlock session;
      juce::AudioProcessor::copyXmlToBinary(*presets.Session(), session);
      plugin->setStateInformation(session.getData(), static_cast<int>(session.getSize()));
      plugin->reset();
      return;
    }
    FAIL() << name;
  }

  juce::AudioProcessorGraph host;
  juce::AudioProcessorValueTreeState state{host, nullptr, "Polymoon", CreateParameters()};
  audio::Presets presets{state, FactorySounds(), juce::File("/nonexistent")};
};

// Loud enough to hear and quiet enough to play a chord on, whichever you step to.
TEST_F(SoundsTest, EachPlaysAChordAtASensibleLevel) {
  ASSERT_GE(FactorySounds().size(), 10u);
  for (const auto& sound : FactorySounds()) {
    LoadSound(sound.name);
    const auto audio = Render(2 * kRate, Chord());
    for (int side : {0, 1}) {
      const float peak = audio.getMagnitude(side, 0, audio.getNumSamples());
      EXPECT_GT(peak, 0.15f) << sound.name << side;
      EXPECT_LT(peak, 0.9f) << sound.name << side;
    }
  }
}

// Quick to speak, and gone by itself while the key is still down.
TEST_F(SoundsTest, APluckDiesAwayUnderAHeldKey) {
  int plucks = 0;
  for (const auto& sound : FactorySounds()) {
    if (!juce::String(sound.name).contains("Pluck")) continue;
    ++plucks;
    LoadSound(sound.name);
    const auto audio = Render(3 * kRate, Chord());
    const auto peak = [&](int from, int samples) { return audio.getMagnitude(from, samples); };
    EXPECT_GT(peak(0, kRate / 20), 0.7f * peak(0, 3 * kRate)) << sound.name;
    EXPECT_LT(peak(2 * kRate, kRate), 0.1f * peak(0, kRate)) << sound.name;
  }
  EXPECT_GE(plucks, 5);
}

}  // namespace
}  // namespace polymoon
