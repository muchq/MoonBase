#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>
#include <limits>

#include "domains/media/libs/audio/testing/plugin_test.h"

// What every effect has to do, whatever it does to the sound.
namespace audio::testing {
namespace {

class EffectTest : public PluginTest {
 protected:
  // The same every time, and different on each side.
  static juce::AudioBuffer<float> Noise(int samples, float level = 0.5f) {
    juce::AudioBuffer<float> audio(2, samples);
    juce::Random random(1);
    for (int i = 0; i < samples; ++i)
      for (int c = 0; c < 2; ++c) audio.setSample(c, i, level * (2.0f * random.nextFloat() - 1.0f));
    return audio;
  }

  juce::AudioBuffer<float> Play(juce::AudioBuffer<float> audio, bool bypassed = false) {
    juce::MidiBuffer midi;
    bypassed ? plugin->processBlockBypassed(audio, midi) : plugin->processBlock(audio, midi);
    return audio;
  }

  void Scramble(juce::Random& random) {
    for (auto* parameter : plugin->getParameters())
      parameter->setValueNotifyingHost(
          random.nextInt(3) == 0 ? static_cast<float>(random.nextInt(2)) : random.nextFloat());
  }
};

TEST_F(EffectTest, ABypassLinesUpWithWhatTheHostIsTold) {
  const auto in = Noise(4096);
  const auto out = Play(in, true);
  const int late = plugin->getLatencySamples();
  for (int c = 0; c < 2; ++c) {
    EXPECT_EQ(out.getMagnitude(c, 0, late), 0.0f);
    for (int i = late; i < 4096; ++i) ASSERT_EQ(out.getSample(c, i), in.getSample(c, i - late));
  }
}

TEST_F(EffectTest, BlockSizeDoesNotChangeTheSound) {
  const auto in = Noise(1000);
  const auto whole = Play(in);
  plugin->reset();
  int block = 1;
  for (int at = 0; at < 1000; at += block, block = block * 3 % 101) {
    block = juce::jmin(block, 1000 - at);
    juce::AudioBuffer<float> part(2, block);
    for (int c = 0; c < 2; ++c) part.copyFrom(c, 0, in, c, at, block);
    part = Play(part);
    for (int i = 0; i < block; ++i)
      ASSERT_EQ(part.getSample(1, i), whole.getSample(1, at + i)) << at + i;
  }
}

TEST_F(EffectTest, MonoSoundsAsBothSidesAlikeDo) {
  auto same = Noise(2048);
  same.copyFrom(1, 0, same, 0, 0, 2048);
  const auto stereo = Play(same);
  auto layout = plugin->getBusesLayout();
  layout.getChannelSet(true, 0) = juce::AudioChannelSet::mono();
  layout.getChannelSet(false, 0) = juce::AudioChannelSet::mono();
  ASSERT_TRUE(plugin->setBusesLayout(layout));
  plugin->prepareToPlay(kRate, 512);
  same.setSize(1, 2048, true);
  const auto mono = Play(same);
  EXPECT_GT(mono.getMagnitude(0, 2048), 0.01f);
  for (int i = 0; i < 2048; ++i) ASSERT_EQ(mono.getSample(0, i), stereo.getSample(0, i)) << i;
}

TEST_F(EffectTest, AResetForgetsWhatCameIn) {
  EXPECT_GT(Play(Noise(4096)).getMagnitude(0, 4096), 0.01f);
  plugin->reset();
  juce::AudioBuffer<float> silence(2, 4096);
  silence.clear();
  EXPECT_EQ(Play(silence).getMagnitude(0, 4096), 0.0f);
}

TEST_F(EffectTest, AnySettingsAndSoundStayFinite) {
  constexpr float kInfinity = std::numeric_limits<float>::infinity();
  juce::Random random(1);
  for (int i = 0; i < 100; ++i) {
    Scramble(random);
    auto in = Noise(2400, i % 2 == 0 ? 1.0f : 100.0f);
    in.setSample(0, random.nextInt(2400), std::numeric_limits<float>::quiet_NaN());
    in.setSample(1, random.nextInt(2400), i % 2 == 0 ? kInfinity : -kInfinity);
    const auto out = Play(in, i % 7 == 0);
    for (int c = 0; c < 2; ++c)
      for (int s = 0; s < 2400; ++s) ASSERT_TRUE(std::isfinite(out.getSample(c, s))) << i;
  }
}

}  // namespace
}  // namespace audio::testing
