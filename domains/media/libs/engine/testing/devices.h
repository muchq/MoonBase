#ifndef DOMAINS_MEDIA_LIBS_ENGINE_TESTING_DEVICES_H
#define DOMAINS_MEDIA_LIBS_ENGINE_TESTING_DEVICES_H

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_events/juce_events.h>

#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/media/libs/engine/midi_ports.h"

// JUCE declares it only where it uses it. Delivers one message, if there is any.
namespace juce::detail {
bool dispatchNextMessageOnSystemQueue(bool return_if_none);
}

namespace engine::testing {

// Lets the message thread catch up.
inline void Settle() {
  while (juce::detail::dispatchNextMessageOnSystemQueue(true)) {
  }
}

// Sound outputs that a test plugs in, plays and pulls out.
struct Outputs {
  static constexpr int kBlock = 512, kRate = 48000;

  juce::StringArray names{"Speakers", "Headphones"};
  int by_default = 0;
  int delay = 0;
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
    int getOutputLatencyInSamples() override { return outputs_.delay; }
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

}  // namespace engine::testing

#endif
