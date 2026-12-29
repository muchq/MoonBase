#include "domains/media/libs/audio/app/midi_ports.h"

#include <utility>

namespace audio {
namespace {

class Port final : public MidiPorts::Connection, private juce::MidiInputCallback {
 public:
  Port(const juce::String& id, MidiPorts::Receive receive)
      : receive_(std::move(receive)), input_(juce::MidiInput::openDevice(id, this)) {
    if (input_ != nullptr) input_->start();
  }

  bool open() const { return input_ != nullptr; }

 private:
  void handleIncomingMidiMessage(juce::MidiInput*, const juce::MidiMessage& message) override {
    receive_(message);
  }

  const MidiPorts::Receive receive_;
  const std::unique_ptr<juce::MidiInput> input_;  // Goes first, as it calls the other.
};

}  // namespace

std::vector<juce::MidiDeviceInfo> SystemMidi::Available() {
  const auto all = juce::MidiInput::getAvailableDevices();
  return {all.begin(), all.end()};
}

std::unique_ptr<MidiPorts::Connection> SystemMidi::Open(const juce::String& id, Receive receive) {
  auto port = std::make_unique<Port>(id, std::move(receive));
  if (!port->open()) return nullptr;
  return port;
}

}  // namespace audio
