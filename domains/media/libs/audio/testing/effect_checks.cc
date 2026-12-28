#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <cmath>
#include <limits>

#include "domains/media/libs/audio/testing/plugin_test.h"

// What every effect has to do, whatever it does to the sound.
namespace audio::testing {
namespace {

class EffectTest : public PluginTest {
 protected:
  juce::AudioBuffer<float> Play(juce::AudioBuffer<float> audio, bool bypassed = false) {
    juce::MidiBuffer midi;
    bypassed ? plugin->processBlockBypassed(audio, midi) : plugin->processBlock(audio, midi);
    return audio;
  }

  juce::AudioBuffer<float> Noise(int samples, float level = 0.5f) {
    juce::AudioBuffer<float> audio(plugin->getTotalNumInputChannels(), samples);
    for (int c = 0; c < audio.getNumChannels(); ++c)
      for (int i = 0; i < samples; ++i)
        audio.setSample(c, i, level * (2.0f * random.nextFloat() - 1.0f));
    return audio;
  }

  // The same settings each time, some of them at an end.
  void Shuffle() {
    for (auto* parameter : plugin->getParameters())
      parameter->setValueNotifyingHost(
          random.nextInt(3) == 0 ? static_cast<float>(random.nextInt(2)) : random.nextFloat());
  }

  juce::Random random{1};
};

TEST_F(EffectTest, SilenceStaysSilent) {
  for (int i = 0; i < 20; ++i) {
    Shuffle();
    EXPECT_EQ(Play(Noise(4800, 0.0f)).getMagnitude(0, 4800), 0.0f);
  }
}

TEST_F(EffectTest, BlockSizeDoesNotChangeTheSound) {
  const auto in = Noise(2000);
  const auto whole = Play(in);
  plugin->reset();
  for (int start = 0, size = 1; start < 2000; start += size, size = std::min(3 * size, 2000)) {
    const int samples = std::min(size, 2000 - start);
    juce::AudioBuffer<float> part(2, samples);
    for (int c = 0; c < 2; ++c) part.copyFrom(c, 0, in, c, start, samples);
    const auto out = Play(part);
    for (int c = 0; c < 2; ++c)
      for (int i = 0; i < samples; ++i)
        ASSERT_EQ(out.getSample(c, i), whole.getSample(c, start + i)) << start + i;
  }
}

// JUCE's wrappers add the bypass and call this in place of processBlock.
TEST_F(EffectTest, ABypassIsTheInputAsLateAsTheHostIsTold) {
  for (const double rate : {44100.0, 48000.0, 96000.0}) {
    plugin->prepareToPlay(rate, 512);
    const int late = plugin->getLatencySamples();
    Play(Noise(4800), true);  // Fades.
    const auto in = Noise(4800);
    const auto out = Play(in, true);
    for (int c = 0; c < 2; ++c)
      for (int i = late; i < 4800; ++i) ASSERT_EQ(out.getSample(c, i), in.getSample(c, i - late));
  }
}

TEST_F(EffectTest, WorksInMono) {
  juce::AudioProcessor::BusesLayout mono;
  mono.inputBuses.add(juce::AudioChannelSet::mono());
  mono.outputBuses.add(juce::AudioChannelSet::mono());
  ASSERT_TRUE(plugin->setBusesLayout(mono));
  plugin->prepareToPlay(kRate, 512);
  EXPECT_GT(Play(Noise(4800)).getMagnitude(0, 4800), 0.01f);
}

TEST_F(EffectTest, AResetForgetsTheSound) {
  Play(Noise(4800));
  plugin->reset();
  EXPECT_EQ(Play(Noise(4800, 0.0f)).getMagnitude(0, 4800), 0.0f);
}

TEST_F(EffectTest, AnythingInWithAnySettingsStaysFinite) {
  for (int i = 0; i < 100; ++i) {
    Shuffle();
    auto in = Noise(4800, i % 2 == 0 ? 1.0f : 100.0f);
    in.setSample(0, 100, std::numeric_limits<float>::quiet_NaN());
    in.setSample(1, 200, std::numeric_limits<float>::infinity());
    in.setSample(0, 300, std::numeric_limits<float>::max());
    in.setSample(1, 400, std::numeric_limits<float>::lowest());
    in.setSample(0, 500, std::numeric_limits<float>::denorm_min());
    const auto out = Play(in, i % 5 == 0);
    for (int c = 0; c < 2; ++c)
      for (int s = 0; s < 4800; ++s) ASSERT_TRUE(std::isfinite(out.getSample(c, s))) << i;
  }
}

}  // namespace
}  // namespace audio::testing
