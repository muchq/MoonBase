#include "domains/media/apps/multienvelope/parameters.h"

#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <array>

#include "domains/media/libs/audio/plugin/plugin.h"

namespace multienvelope {
namespace {

class Host final : public audio::Plugin {
 public:
  Host() : Plugin(BusesProperties(), "ParametersTest", CreateParameters(), FactorySounds()) {}
  using Plugin::state;
  void prepareToPlay(double, int) override {}
  void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
  double getTailLengthSeconds() const override { return 0.0; }
  bool acceptsMidi() const override { return false; }
  juce::AudioProcessorEditor* createEditor() override { return nullptr; }
};

class PatchReaderTest : public ::testing::Test {
 protected:
  // Sets it, and says what it came to.
  float Set(const char* id, float value) {
    auto& parameter = *host.state().getParameter(id);
    parameter.setValueNotifyingHost(parameter.convertTo0to1(value));
    return host.state().getRawParameterValue(id)->load();
  }

  juce::ScopedJuceInitialiser_GUI juce_;
  Host host;
  PatchReader reader{host.state()};
};

// No two alike, so one read from another's parameter shows.
TEST_F(PatchReaderTest, EverySettingIsReadFromItsOwnParameter) {
  Patch expected;
  std::array<int, kOutputs> controllers;
  float next = 0.0f;
  const auto some = [&] { return next += 0.013f; };
  for (size_t i = 0; i < kEnvelopes; ++i) {
    const auto& ids = id::kEnvelope[i];
    const bool odd = i % 2 != 0;
    auto& envelope = expected.envelopes[i];
    Set(ids.shape, odd ? 0.0f : 1.0f);
    envelope.custom = !odd;
    envelope.adsr.attack_s = Set(ids.attack, 0.1f + some());
    envelope.adsr.decay_s = Set(ids.decay, 0.1f + some());
    envelope.adsr.sustain = Set(ids.sustain, some());
    envelope.adsr.release_s = Set(ids.release, 0.1f + some());
    envelope.adsr.attack_bend = Set(ids.attack_bend, -some());
    envelope.adsr.decay_bend = Set(ids.decay_bend, some());
    envelope.adsr.release_bend = Set(ids.release_bend, -some());
    envelope.length_s = Set(ids.length, 1.0f + some());
    Set(ids.notes, odd ? 1.0f : 0.0f);
    envelope.every_note = !odd;
    envelope.amount = Set(ids.amount, some());
    Set(ids.way, i < 2 ? 1.0f : 0.0f);
    envelope.upside_down = i < 2;
    controllers[i] = static_cast<int>(Set(ids.cc, static_cast<float>(20 + i)));
  }
  for (size_t i = 0; i < kLfos; ++i) {
    const auto& ids = id::kLfo[i];
    auto& lfo = expected.lfos[i];
    lfo.wave = static_cast<Wave>(3 + 2 * i);
    Set(ids.shape, static_cast<float>(lfo.wave));
    lfo.sync = static_cast<int>(4 + i);
    Set(ids.sync, static_cast<float>(lfo.sync));
    lfo.hz = Set(ids.rate, 1.0f + some());
    lfo.run = static_cast<audio::LfoRun>((i + 1) % 3);
    Set(ids.run, static_cast<float>(lfo.run));
    Set(ids.polarity, i % 2 == 0 ? 1.0f : 0.0f);
    lfo.one_way = i % 2 == 0;
    lfo.amount = Set(ids.amount, some());
    controllers[kEnvelopes + i] = static_cast<int>(Set(ids.cc, static_cast<float>(90 + i)));
  }
  const Patch read = reader.Read();
  for (size_t i = 0; i < kEnvelopes; ++i) EXPECT_EQ(read.envelopes[i], expected.envelopes[i]) << i;
  for (size_t i = 0; i < kLfos; ++i) EXPECT_EQ(read.lfos[i], expected.lfos[i]) << i;
  EXPECT_EQ(reader.Controllers(), controllers);
  EXPECT_EQ(controllers, (std::array<int, kOutputs>{20, 21, 22, 23, 90, 91, 92, 93}));
}

TEST_F(PatchReaderTest, AControllerStopsBeforeTheOrdersToASynth) {
  EXPECT_EQ(reader.Controllers(), (std::array<int, kOutputs>{})) << "None, to start with";
  EXPECT_EQ(Set(id::kLfo[3].cc, 500.0f), 119.0f);
  EXPECT_EQ(host.state().getParameter(id::kLfo[3].cc)->getCurrentValueAsText(), "CC 119");
  Set(id::kLfo[3].cc, 0.0f);
  EXPECT_EQ(host.state().getParameter(id::kLfo[3].cc)->getCurrentValueAsText(), "Off");
}

}  // namespace
}  // namespace multienvelope
