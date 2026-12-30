#ifndef DOMAINS_MEDIA_LIBS_AUDIO_TESTING_APP_TEST_H
#define DOMAINS_MEDIA_LIBS_AUDIO_TESTING_APP_TEST_H

#include <gtest/gtest.h>
#include <juce_audio_utils/juce_audio_utils.h>

#include <algorithm>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/media/libs/audio/app/midi_ports.h"
#include "domains/media/libs/audio/app/player.h"

// JUCE declares it only where it uses it. Delivers one message, if there is any.
namespace juce::detail {
bool dispatchNextMessageOnSystemQueue(bool return_if_none);
}

namespace audio::testing {

// Sound outputs that a test plugs in, plays and pulls out.
struct Outputs {
  static constexpr int kBlock = 512, kRate = 48000;

  juce::StringArray names{"Speakers", "Headphones"};
  int by_default = 0;
  juce::StringArray broken;  // Listed, but they don't open.
  juce::AudioIODeviceCallback* playing = nullptr;
  std::string opened;  // In order.
  std::string inputs;  // That anything asked for.

  class Device final : public juce::AudioIODevice {
   public:
    Device(Outputs& outputs, const juce::String& name)
        : AudioIODevice(name, "Test"), outputs_(outputs) {}
    ~Device() override { close(); }

    juce::StringArray getOutputChannelNames() override { return {"Left", "Right"}; }
    juce::StringArray getInputChannelNames() override { return {"Microphone"}; }
    juce::Array<double> getAvailableSampleRates() override { return {44100.0, 48000.0}; }
    juce::Array<int> getAvailableBufferSizes() override { return {32, 64, 128, 256, 512, 4096}; }
    int getDefaultBufferSize() override { return kBlock; }
    juce::String open(const juce::BigInteger& in, const juce::BigInteger& out, double rate,
                      int samples) override {
      if (!in.isZero()) outputs_.inputs += "channels of " + getName().toStdString();
      if (outputs_.broken.contains(getName())) return error_ = "It is broken";
      channels_ = out;
      rate_ = rate;
      samples_ = samples;
      open_ = true;
      outputs_.opened += (outputs_.opened.empty() ? "" : ", ") + getName().toStdString();
      return {};
    }
    void close() override { stop(), open_ = false; }
    bool isOpen() override { return open_; }
    void start(juce::AudioIODeviceCallback* callback) override {
      callback->audioDeviceAboutToStart(this);
      outputs_.playing = callback_ = callback;
    }
    void stop() override {
      if (callback_ == nullptr) return;
      outputs_.playing = nullptr;
      std::exchange(callback_, nullptr)->audioDeviceStopped();
    }
    bool isPlaying() override { return callback_ != nullptr; }
    juce::String getLastError() override { return error_; }
    int getCurrentBufferSizeSamples() override { return samples_; }
    double getCurrentSampleRate() override { return rate_; }
    int getCurrentBitDepth() override { return 32; }
    juce::BigInteger getActiveOutputChannels() const override { return channels_; }
    juce::BigInteger getActiveInputChannels() const override { return {}; }
    int getOutputLatencyInSamples() override { return 0; }
    int getInputLatencyInSamples() override { return 0; }

   private:
    Outputs& outputs_;
    juce::AudioIODeviceCallback* callback_ = nullptr;
    juce::BigInteger channels_;
    juce::String error_;
    double rate_ = kRate;  // As it was already playing.
    int samples_ = 0;
    bool open_ = false;
  };

  class Type final : public juce::AudioIODeviceType {
   public:
    explicit Type(Outputs& outputs) : AudioIODeviceType("Test"), outputs_(outputs) {
      outputs_.type_ = this;
    }
    ~Type() override { outputs_.type_ = nullptr; }
    void scanForDevices() override {}
    juce::StringArray getDeviceNames(bool input) const override {
      return input ? juce::StringArray{"Microphone"} : outputs_.names;
    }
    int getDefaultDeviceIndex(bool) const override { return outputs_.by_default; }
    int getIndexOfDevice(juce::AudioIODevice* device, bool) const override {
      return device == nullptr ? -1 : outputs_.names.indexOf(device->getName());
    }
    bool hasSeparateInputsAndOutputs() const override { return true; }
    juce::AudioIODevice* createDevice(const juce::String& output,
                                      const juce::String& input) override {
      if (input.isNotEmpty()) outputs_.inputs += input.toStdString();
      return new Device(outputs_, output);
    }
    using AudioIODeviceType::callDeviceChangeListeners;

   private:
    Outputs& outputs_;
  };

  // As pulling out one that nothing watches does.
  void Die() { playing = nullptr; }

  void Become(const juce::StringArray& now) {
    names = now;
    type_->callDeviceChangeListeners();
  }

 private:
  Type* type_ = nullptr;
};

// Keyboards that a test plugs in, plays and pulls out. "One#2" is another of the same name as
// "One".
class Keyboards final : public MidiPorts {
 public:
  std::vector<juce::MidiDeviceInfo> Available() override {
    std::vector<juce::MidiDeviceInfo> all;
    for (const auto& name : names)
      all.push_back({name.upToFirstOccurrenceOf("#", false, false), "id of " + name});
    return all;
  }
  std::unique_ptr<Connection> Open(const juce::String& id, Receive receive) override {
    if (busy.contains(id.fromFirstOccurrenceOf("id of ", false, false))) return nullptr;
    struct Open final : Connection {
      Open(Keyboards& from, juce::String its) : keyboards(from), id(std::move(its)) {}
      ~Open() override { keyboards.open_.erase(id); }
      bool alive() const override { return !keyboards.dead_.contains(id); }
      Keyboards& keyboards;
      const juce::String id;
    };
    dead_.erase(id);
    open_[id] = std::move(receive);
    return std::make_unique<Open>(*this, id);
  }

  void Plug(const juce::String& name) { names.add(name), on_change(); }
  void Unplug(const juce::String& name) { names.removeString(name), on_change(); }
  // Faster than anything looks, so what was open is dead.
  void Replug(const juce::String& name) {
    dead_.insert("id of " + name);
    open_.erase("id of " + name);
    on_change();
  }
  // What nothing has opened is lost.
  void Play(const juce::String& name, const juce::MidiMessage& message) {
    if (const auto it = open_.find("id of " + name); it != open_.end()) it->second(message);
  }

  juce::StringArray names;
  juce::StringArray busy;

 private:
  std::map<juce::String, Receive> open_;
  std::set<juce::String> dead_;
};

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

  // Lets the message thread catch up.
  static void Settle() {
    while (juce::detail::dispatchNextMessageOnSystemQueue(true)) {
    }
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
