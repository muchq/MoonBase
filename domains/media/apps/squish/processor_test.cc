#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>

#include "domains/media/apps/squish/parameters.h"
#include "domains/media/libs/audio/plugin/effect.h"
#include "domains/media/libs/audio/testing/plugin_test.h"

namespace squish {
namespace {

constexpr int kRate = audio::testing::kRate;
const auto kNone = juce::AudioChannelSet::disabled();
const auto kMono = juce::AudioChannelSet::mono();
const auto kStereo = juce::AudioChannelSet::stereo();

// Only the parameters, where a test can read them as the sound does.
class Bare final : public audio::Effect {
 public:
  Bare() : Effect("Bare", CreateParameters(), FactorySounds()) {}
  using Effect::state;
  double getTailLengthSeconds() const override { return 0.0; }
  juce::AudioProcessorEditor* createEditor() override { return nullptr; }

 private:
  int Prepare(float) override { return 0; }
  void Silence() override {}
  void Process(const audio::Block&) override {}
};

// Through the plug-in as a host has it, with its second input.
class ProcessorTest : public audio::testing::PluginTest {
 protected:
  void Lay(const juce::AudioChannelSet& main, const juce::AudioChannelSet& side) {
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add(main);
    layout.inputBuses.add(side);
    layout.outputBuses.add(main);
    ASSERT_TRUE(plugin->setBusesLayout(layout));
    plugin->prepareToPlay(kRate, 512);
  }

  void Set(const char* id, float value) {
    auto& parameter = Parameter(id);
    parameter.setValueNotifyingHost(parameter.convertTo0to1(value));
  }

  // Half a second of 200 Hz, with 1 kHz in the sidechain. Returns how loud the end of it
  // comes out, in decibels, on every channel alike.
  float Play(float track_db, float side_db = -200.0f) {
    const int main = plugin->getMainBusNumInputChannels();
    juce::AudioBuffer<float> audio(plugin->getTotalNumInputChannels(), kRate / 2);
    for (int c = 0; c < audio.getNumChannels(); ++c)
      for (int i = 0; i < audio.getNumSamples(); ++i)
        audio.setSample(c, i,
                        juce::Decibels::decibelsToGain(c < main ? track_db : side_db, -150.0f) *
                            static_cast<float>(std::sin(juce::MathConstants<double>::twoPi *
                                                        (c < main ? 200.0 : 1000.0) * i / kRate)));
    juce::MidiBuffer midi;
    plugin->processBlock(audio, midi);
    const float left = audio.getMagnitude(0, kRate / 4, kRate / 4);
    if (main > 1) EXPECT_EQ(audio.getMagnitude(1, kRate / 4, kRate / 4), left);
    return juce::Decibels::gainToDecibels(left, -200.0f);
  }
};

TEST_F(ProcessorTest, AnySidechainDucksAnyTrackAndIsNotHeard) {
  Set(id::kSidechain, 1.0f);
  Set(id::kThreshold, -30.0f);
  Set(id::kRatio, 10.0f);
  for (const auto& main : {kMono, kStereo})
    for (const auto& side : {kMono, kStereo}) {
      Lay(main, side);
      EXPECT_NEAR(Play(-40.0f, 0.0f), -67.0f, 0.2f);
      Lay(main, side);
      EXPECT_NEAR(Play(-40.0f), -40.0f, 0.01f);
      Lay(main, side);
      EXPECT_LE(Play(-200.0f, 0.0f), -200.0f);
    }
}

TEST_F(ProcessorTest, TheSidechainOnlyCountsWhenItIsOn) {
  Lay(kStereo, kStereo);
  EXPECT_NEAR(Play(-30.0f, 0.0f), -30.0f, 0.01f);
  EXPECT_NEAR(Play(0.0f), -12.0f, 0.2f);
}

TEST_F(ProcessorTest, WithNoSidechainItListensToTheTrackEitherWay) {
  for (const auto& main : {kMono, kStereo}) {
    for (float on : {0.0f, 1.0f}) {
      Lay(main, kNone);
      Set(id::kSidechain, on);
      EXPECT_NEAR(Play(0.0f), -12.0f, 0.2f) << on;
    }
  }
}

TEST_F(ProcessorTest, NothingComesOutLate) {
  Lay(kStereo, kStereo);
  EXPECT_EQ(plugin->getLatencySamples(), 0);
}

TEST_F(ProcessorTest, EachKnobSetsWhatItSays) {
  Bare bare;
  auto& state = bare.state();
  const SettingsReader reader(state);
  const auto set = [&](const char* id, float value) {
    auto& parameter = *state.getParameter(id);
    parameter.setValueNotifyingHost(parameter.convertTo0to1(value));
  };
  EXPECT_EQ(reader.Read().low_cut_hz, 0.0f) << "Off";
  EXPECT_FALSE(reader.Read().external);
  set(id::kThreshold, -31.0f);
  set(id::kRatio, 7.0f);
  set(id::kKnee, 9.0f);
  set(id::kAttack, 0.004f);
  set(id::kRelease, 0.4f);
  set(id::kSidechain, 1.0f);
  set(id::kLowCut, 150.0f);
  set(id::kMakeup, 11.0f);
  set(id::kMix, 0.3f);
  const auto now = reader.Read();
  EXPECT_NEAR(now.threshold_db, -31.0f, 1e-3f);
  EXPECT_NEAR(now.ratio, 7.0f, 1e-3f);
  EXPECT_NEAR(now.knee_db, 9.0f, 1e-3f);
  EXPECT_NEAR(now.attack_s, 0.004f, 1e-5f);
  EXPECT_NEAR(now.release_s, 0.4f, 1e-3f);
  EXPECT_TRUE(now.external);
  EXPECT_NEAR(now.low_cut_hz, 150.0f, 0.01f);
  EXPECT_NEAR(now.makeup_db, 11.0f, 1e-3f);
  EXPECT_NEAR(now.mix, 0.3f, 1e-3f);
}

TEST_F(ProcessorTest, ReadingsKeepWhatMatters) {
  const auto reads = [&](const char* id, float value) {
    Set(id, value);
    return Parameter(id).getCurrentValueAsText();
  };
  EXPECT_EQ(reads(id::kAttack, 0.0003f), "0.3 ms");
  EXPECT_EQ(reads(id::kAttack, 0.05f), "50 ms");
  EXPECT_EQ(reads(id::kRatio, 2.5f), "2.5:1");
  EXPECT_EQ(reads(id::kLowCut, 20.0f), "Off");
  EXPECT_EQ(reads(id::kLowCut, 120.0f), "120 Hz");
}

// So that stepping through them compares how they sound, and not how loud they are.
TEST_F(ProcessorTest, PresetsComeOutAboutAsLoudAsTheTrack) {
  for (const auto& sound : FactorySounds()) {
    plugin.reset(createPluginFilter());
    Lay(kStereo, kStereo);  // With nothing in the sidechain to duck for.
    for (const auto& [id, value] : sound.settings) Set(id, value);
    EXPECT_NEAR(Play(-12.0f), -12.0f, 6.0f) << sound.name;
  }
}

}  // namespace
}  // namespace squish
