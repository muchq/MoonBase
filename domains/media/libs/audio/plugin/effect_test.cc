#include "domains/media/libs/audio/plugin/effect.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <string>

#include "domains/media/libs/audio/plugin/parameters.h"

namespace audio {
namespace {

// Turns the sides down differently, and leaves them alone when bypassed.
class Toy final : public Effect {
 public:
  Toy() : Effect("Toy", Controls(), {{"Plain", {}}}) {}

  double getTailLengthSeconds() const override { return 0.0; }
  juce::AudioProcessorEditor* createEditor() override { return nullptr; }

  float sample_rate = 0.0f;
  int silenced = 0;

 private:
  static juce::AudioProcessorValueTreeState::ParameterLayout Controls() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add(Float("level", "Level", {0.0f, 1.0f, 0.5f}, 0.5f, kPercent));
    return layout;
  }
  int Prepare(float rate) override {
    sample_rate = rate;
    return static_cast<int>(rate / 1000.0f);
  }
  void Silence() override { ++silenced; }
  void Process(float* left, float* right, int samples, bool bypassed) override {
    const auto scale = [&](float* side, float by) {
      std::transform(side, side + samples, side, [&](float s) { return bypassed ? s : s * by; });
    };
    scale(left, 0.5f);
    if (right != nullptr) scale(right, 0.25f);
  }
};

class EffectTest : public ::testing::Test {
 protected:
  juce::AudioBuffer<float> Play(int channels, bool bypassed = false) {
    juce::AudioBuffer<float> audio(channels, 64);
    for (int c = 0; c < channels; ++c)
      juce::FloatVectorOperations::fill(audio.getWritePointer(c), 1.0f, 64);
    juce::MidiBuffer midi;
    bypassed ? toy.processBlockBypassed(audio, midi) : toy.processBlock(audio, midi);
    return audio;
  }

  juce::ScopedJuceInitialiser_GUI juce_;
  Toy toy;
};

TEST_F(EffectTest, EachSideGoesInAndComesOutInPlace) {
  const auto stereo = Play(2);
  EXPECT_EQ(stereo.getSample(0, 63), 0.5f);
  EXPECT_EQ(stereo.getSample(1, 63), 0.25f);
  EXPECT_EQ(Play(1).getSample(0, 63), 0.5f);
  Play(0);
}

TEST_F(EffectTest, ABypassReachesTheEffect) {
  EXPECT_EQ(Play(2, true).getSample(1, 63), 1.0f);
  EXPECT_EQ(Play(2).getSample(1, 63), 0.25f);
}

TEST_F(EffectTest, TheHostIsToldHowLateTheSoundIs) {
  toy.prepareToPlay(48000.0, 512);
  EXPECT_EQ(toy.sample_rate, 48000.0f);
  EXPECT_EQ(toy.getLatencySamples(), 48);
  toy.prepareToPlay(96000.0, 512);
  EXPECT_EQ(toy.getLatencySamples(), 96);
}

// A host may reset from another thread while a block plays.
TEST_F(EffectTest, AResetWaitsForTheNextBlock) {
  toy.reset();
  EXPECT_EQ(toy.silenced, 0);
  Play(2);
  Play(2);
  EXPECT_EQ(toy.silenced, 1);
}

// Audio Units are reset as a bypass begins, which would leave a gap.
TEST_F(EffectTest, ABypassPlaysOnThroughAReset) {
  toy.reset();
  Play(2, true);
  Play(2);
  EXPECT_EQ(toy.silenced, 0);
}

TEST_F(EffectTest, AsManyChannelsComeOutAsGoIn) {
  const auto supports = [&](const juce::AudioChannelSet& in, const juce::AudioChannelSet& out) {
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add(in);
    layout.outputBuses.add(out);
    return toy.checkBusesLayoutSupported(layout);
  };
  const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
  EXPECT_TRUE(supports(mono, mono));
  EXPECT_TRUE(supports(stereo, stereo));
  EXPECT_FALSE(supports(mono, stereo));
  EXPECT_FALSE(supports(stereo, mono));
  const auto surround = juce::AudioChannelSet::create5point1();
  EXPECT_FALSE(supports(surround, surround));
}

}  // namespace
}  // namespace audio
