#include "domains/media/libs/audio/app/midi_ports.h"

#include <utility>

namespace audio {
namespace {

class Port final : public MidiPorts::Connection,
                   private juce::MidiInputCallback,
                   private juce::ump::DisconnectionListener {
 public:
  Port(const juce::String& id, MidiPorts::Receive receive, std::function<void()> on_gone)
      : receive_(std::move(receive)),
        on_gone_(std::move(on_gone)),
        input_(juce::MidiInput::openDevice(id, this)) {
    if (input_ == nullptr) return;
    input_->addDisconnectionListener(*this);
    input_->start();
  }
  ~Port() override {
    if (input_ != nullptr) input_->removeDisconnectionListener(*this);
  }

  bool alive() const override { return alive_; }
  bool open() const { return input_ != nullptr; }

 private:
  void handleIncomingMidiMessage(juce::MidiInput*, const juce::MidiMessage& message) override {
    receive_(message);
  }

  void disconnected() override {
    alive_ = false;
    on_gone_();
  }

  const MidiPorts::Receive receive_;
  const std::function<void()> on_gone_;
  bool alive_ = true;
  const std::unique_ptr<juce::MidiInput> input_;  // Goes first, as it calls the other.
};

}  // namespace

std::vector<juce::MidiDeviceInfo> SystemMidi::Available() {
  const auto all = juce::MidiInput::getAvailableDevices();
  return {all.begin(), all.end()};
}

std::unique_ptr<MidiPorts::Connection> SystemMidi::Open(const juce::String& id, Receive receive) {
  auto port = std::make_unique<Port>(id, std::move(receive), [this] { triggerAsyncUpdate(); });
  if (!port->open()) return nullptr;
  return port;
}

}  // namespace audio
