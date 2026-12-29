#include "domains/media/libs/audio/plugin/effect.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <string>

#include "domains/media/libs/audio/plugin/parameters.h"
#include "domains/media/libs/audio/testing/play_head.h"

namespace audio {
namespace {

// Turns the sides down differently, and leaves them alone when bypassed.
class Toy final : public Effect {
 public:
  explicit Toy(Sidechain sidechain = Sidechain::kNone)
      : Effect("Toy", Controls(), {{"Plain", {}}}, sidechain) {}

  double getTailLengthSeconds() const override { return 0.0; }
  juce::AudioProcessorEditor* createEditor() override { return nullptr; }

  float sample_rate = 0.0f;
  int silenced = 0;
  Song heard;                                 // As the last block played.
  float side_left = 0.0f, side_right = 0.0f;  // The first of each, or -1 with none.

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
  void Process(const Block& block) override {
    const auto scale = [&](float* side, float by) {
      std::transform(side, side + block.samples, side,
                     [&](float s) { return block.bypassed ? s : s * by; });
    };
    heard = song();
    scale(block.left, 0.5f);
    if (block.right != nullptr) scale(block.right, 0.25f);
    side_left = block.side_left == nullptr ? -1.0f : block.side_left[0];
    side_right = block.side_right == nullptr ? -1.0f : block.side_right[0];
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

TEST_F(EffectTest, KnowsTheSongBypassedOrNot) {
  testing::PlayHead host;
  toy.setPlayHead(&host);
  for (bool bypassed : {false, true}) {
    host.Play(bypassed ? 90.0 : 174.0, 9.5);
    Play(2, bypassed);
    EXPECT_EQ(toy.heard.bpm, bypassed ? 90.0 : 174.0);
    EXPECT_EQ(toy.heard.position, 9.5);
  }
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

class SidechainTest : public ::testing::Test {
 protected:
  static constexpr auto kNone = juce::AudioChannelSet::disabled;
  static constexpr auto kMono = juce::AudioChannelSet::mono;
  static constexpr auto kStereo = juce::AudioChannelSet::stereo;

  static bool Lay(Toy& toy, const juce::AudioChannelSet& main, const juce::AudioChannelSet& side) {
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add(main);
    layout.inputBuses.add(side);
    layout.outputBuses.add(main);
    return toy.setBusesLayout(layout);
  }
  // Every channel is its own number, from 1.
  static juce::AudioBuffer<float> Play(Toy& toy) {
    juce::AudioBuffer<float> audio(toy.getTotalNumInputChannels(), 64);
    for (int c = 0; c < audio.getNumChannels(); ++c)
      juce::FloatVectorOperations::fill(audio.getWritePointer(c), static_cast<float>(c + 1), 64);
    juce::MidiBuffer midi;
    toy.processBlock(audio, midi);
    return audio;
  }

  juce::ScopedJuceInitialiser_GUI juce_;
  Toy toy{Effect::Sidechain::kOptional};
};

TEST_F(SidechainTest, IsASecondInputThatIsOffUntilTheHostAsks) {
  EXPECT_EQ(Toy().getBusCount(true), 1);
  ASSERT_EQ(toy.getBusCount(true), 2);
  EXPECT_EQ(toy.getBus(true, 1)->getName(), "Sidechain");
  EXPECT_FALSE(toy.getBus(true, 1)->isEnabled());
  EXPECT_FALSE(toy.getBus(true, 1)->isMain());
  Play(toy);
  EXPECT_EQ(toy.side_left, -1.0f);
}

TEST_F(SidechainTest, IsMonoOrStereoOnMonoOrStereo) {
  struct Case {
    juce::AudioChannelSet main, side;
    float left, right;
  };
  for (const auto& [main, side, left, right] : {Case{kMono(), kNone(), -1.0f, -1.0f},
                                                {kMono(), kMono(), 2.0f, -1.0f},
                                                {kMono(), kStereo(), 2.0f, 3.0f},
                                                {kStereo(), kNone(), -1.0f, -1.0f},
                                                {kStereo(), kMono(), 3.0f, -1.0f},
                                                {kStereo(), kStereo(), 3.0f, 4.0f}}) {
    ASSERT_TRUE(Lay(toy, main, side));
    const auto out = Play(toy);
    EXPECT_EQ(toy.side_left, left);
    EXPECT_EQ(toy.side_right, right);
    EXPECT_EQ(out.getSample(0, 63), 0.5f);
    if (main == kStereo()) EXPECT_EQ(out.getSample(1, 63), 0.5f);
  }
  EXPECT_FALSE(Lay(toy, kStereo(), juce::AudioChannelSet::create5point1()));
}

}  // namespace
}  // namespace audio
