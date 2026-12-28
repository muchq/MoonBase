#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>

#include "domains/media/apps/moonroof/factory_sounds.h"
#include "domains/media/apps/moonroof/parameters.h"
#include "domains/media/libs/audio/testing/plugin_test.h"

namespace moonroof {
namespace {

constexpr int kRate = audio::testing::kRate;

class ProcessorTest : public audio::testing::PluginTest {
 protected:
  void Set(const juce::String& id, float value) {
    auto& parameter = Parameter(id);
    parameter.setValueNotifyingHost(parameter.convertTo0to1(value));
  }

  // A second of 100 Hz at this level. Settled, and in stereo.
  juce::AudioBuffer<float> Play(float db) {
    juce::AudioBuffer<float> audio(2, kRate);
    for (int c = 0; c < 2; ++c)
      for (int i = 0; i < kRate; ++i)
        audio.setSample(
            c, i,
            juce::Decibels::decibelsToGain(db) *
                std::sin(juce::MathConstants<float>::twoPi * static_cast<float>(i % 480) / 480.0f));
    juce::MidiBuffer midi;
    plugin->processBlock(audio, midi);
    return audio;
  }
  static float Db(const juce::AudioBuffer<float>& audio) {
    return juce::Decibels::gainToDecibels(audio.getMagnitude(kRate / 2, kRate / 2));
  }
};

TEST_F(ProcessorTest, AFreshOneChangesNoLevel) {
  EXPECT_NEAR(Db(Play(-1.5f)), -1.5f, 0.001f);
  EXPECT_NEAR(Db(Play(6.0f)), -1.0f, 0.1f);
}

TEST_F(ProcessorTest, PullingTheThresholdDownMakesItLouderUpToTheCeiling) {
  Set(id::kThreshold, -13.0f);
  EXPECT_NEAR(Db(Play(-20.0f)), -8.0f, 0.01f);
  EXPECT_NEAR(Db(Play(-13.5f)), -1.5f, 0.01f);
  EXPECT_NEAR(Db(Play(-6.0f)), -1.0f, 0.1f);
}

TEST_F(ProcessorTest, TheCeilingSetsWhereItStops) {
  Set(id::kThreshold, -13.0f);
  Set(id::kCeiling, -4.0f);
  EXPECT_NEAR(Db(Play(-6.0f)), -4.0f, 0.1f);
}

TEST_F(ProcessorTest, TheHostIsToldHowLateTheSoundReallyIs) {
  for (const double rate : {44100.0, 48000.0, 96000.0}) {
    plugin->prepareToPlay(rate, 512);
    const int late = plugin->getLatencySamples();
    EXPECT_GT(late, 0);
    for (const bool bypassed : {false, true}) {
      juce::MidiBuffer midi;
      for (int block = 0; block < 2; ++block) {  // The first for a bypass to fade in.
        juce::AudioBuffer<float> audio(2, 4800);
        audio.clear();
        audio.setSample(0, 1000, 0.5f);
        bypassed ? plugin->processBlockBypassed(audio, midi) : plugin->processBlock(audio, midi);
        if (block == 0) continue;
        EXPECT_NEAR(audio.getSample(0, 1000 + late), 0.5f, 1e-6f) << rate << bypassed;
        audio.setSample(0, 1000 + late, 0.0f);
        EXPECT_EQ(audio.getMagnitude(0, 4800), 0.0f) << rate << bypassed;
      }
    }
  }
}

TEST_F(ProcessorTest, EveryControlReachesTheLimiter) {
  juce::AudioProcessorGraph host;
  juce::AudioProcessorValueTreeState state(host, nullptr, "Moonroof", CreateParameters());
  const SettingsReader reader(state);
  const auto set = [&](const char* id, float value) {
    auto& parameter = *state.getParameter(id);
    parameter.setValueNotifyingHost(parameter.convertTo0to1(value));
  };
  EXPECT_TRUE(reader.Read().automatic);
  set(id::kThreshold, -7.5f);
  set(id::kCeiling, -2.5f);
  set(id::kMode, 1.0f);
  set(id::kRelease, 0.25f);
  EXPECT_NEAR(reader.Read().threshold_db, -7.5f, 1e-4f);
  EXPECT_NEAR(reader.Read().ceiling_db, -2.5f, 1e-4f);
  EXPECT_FALSE(reader.Read().automatic);
  EXPECT_NEAR(reader.Read().release_s, 0.25f, 1e-4f);
}

TEST_F(ProcessorTest, TheBuiltInSettingsAreInRangeAndTheFirstIsTheDefaults) {
  EXPECT_TRUE(FactorySounds().front().settings.empty());
  for (const auto& sound : FactorySounds())
    for (const auto& [id, value] : sound.settings) {
      const auto& range = Parameter(id).getNormalisableRange();
      EXPECT_GE(value, range.start) << sound.name << " " << id;
      EXPECT_LE(value, range.end) << sound.name << " " << id;
    }
}

}  // namespace
}  // namespace moonroof
