#ifndef DOMAINS_MEDIA_LIBS_AUDIO_TESTING_APP_TEST_H
#define DOMAINS_MEDIA_LIBS_AUDIO_TESTING_APP_TEST_H

#include <gtest/gtest.h>
#include <juce_audio_utils/juce_audio_utils.h>

#include <algorithm>
#include <memory>
#include <optional>
#include <string>

#include "domains/media/libs/audio/app/player.h"
#include "domains/media/libs/engine/testing/devices.h"

namespace audio::testing {

using engine::testing::Keyboards;
using engine::testing::Outputs;
using engine::testing::Settle;

// Hears what a synth would be sent.
class Ear final : public juce::AudioProcessor {
 public:
  Ear() : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo())) {}

  std::string heard;

  const juce::String getName() const override { return "Ear"; }
  void prepareToPlay(double, int) override {}
  void releaseResources() override {}
  using AudioProcessor::processBlock;
  void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer& midi) override {
    for (const auto event : midi) heard += event.getMessage().getDescription().toStdString() + "\n";
  }
  double getTailLengthSeconds() const override { return 0.0; }
  bool acceptsMidi() const override { return true; }
  bool producesMidi() const override { return false; }
  juce::AudioProcessorEditor* createEditor() override { return nullptr; }
  bool hasEditor() const override { return false; }
  int getNumPrograms() override { return 1; }
  int getCurrentProgram() override { return 0; }
  void setCurrentProgram(int) override {}
  const juce::String getProgramName(int) override { return {}; }
  void changeProgramName(int, const juce::String&) override {}
  void getStateInformation(juce::MemoryBlock&) override {}
  void setStateInformation(const void*, int) override {}
};

// An app with the synth it is linked with, but for its window.
class AppTest : public ::testing::Test {
 protected:
  void SetUp() override { Launch(); }

  // Also as if it had been quit, if it is running.
  void Launch() {
    Quit();
    synth.reset(createPluginFilter());
    player.emplace(*synth, keyboards, file.getFile(), std::make_unique<Outputs::Type>(outputs));
  }
  virtual void Quit() {
    player.reset();
    synth.reset();
  }

  // How loud the next blocks are, or -1 with nothing playing.
  float Listen(int blocks = 8) {
    if (outputs.playing == nullptr) return -1.0f;
    juce::AudioBuffer<float> audio(2, Outputs::kBlock);
    float peak = 0.0f;
    for (int i = 0; i < blocks; ++i) {
      outputs.playing->audioDeviceIOCallbackWithContext(nullptr, 0, audio.getArrayOfWritePointers(),
                                                        2, Outputs::kBlock, {});
      peak = std::max(peak, audio.getMagnitude(0, Outputs::kBlock));
    }
    return peak;
  }
  // Whether it falls silent, given longer than any sound takes to end.
  bool Ends() {
    Listen(20 * Outputs::kRate / Outputs::kBlock);
    return Listen() == 0.0f;
  }

  // Whether anything holds it.
  bool Held(int note) { return player->keyboard().isNoteOnForChannels(0xffff, note); }

  static juce::MidiMessage On(int note = 48) {
    return juce::MidiMessage::noteOn(1, note, juce::uint8{100});
  }
  static juce::MidiMessage Off(int note = 48) { return juce::MidiMessage::noteOff(1, note); }
  static juce::MidiMessage Pedal(bool down) {
    return juce::MidiMessage::controllerEvent(1, 64, down ? 127 : 0);
  }

  const juce::ScopedJuceInitialiser_GUI juce_;
  const juce::TemporaryFile file{".settings"};
  Outputs outputs;
  Keyboards keyboards;
  std::unique_ptr<juce::AudioProcessor> synth;
  std::optional<Player> player;
};

}  // namespace audio::testing

#endif
