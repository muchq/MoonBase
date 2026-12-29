#ifndef DOMAINS_MEDIA_LIBS_AUDIO_APP_MIDI_PORTS_H
#define DOMAINS_MEDIA_LIBS_AUDIO_APP_MIDI_PORTS_H

#include <juce_audio_devices/juce_audio_devices.h>

#include <functional>
#include <memory>
#include <vector>

namespace audio {

// Where an app's MIDI comes from: the system's inputs, or a test's.
class MidiPorts {
 public:
  // Called on any thread.
  using Receive = std::function<void(const juce::MidiMessage&)>;
  // Open until it is gone.
  class Connection {
   public:
    virtual ~Connection() = default;
  };

  virtual ~MidiPorts() = default;

  virtual std::vector<juce::MidiDeviceInfo> Available() = 0;
  // Null if it can't be opened.
  virtual std::unique_ptr<Connection> Open(const juce::String& id, Receive receive) = 0;

  // One has come or gone.
  std::function<void()> on_change = [] {};
};

class SystemMidi final : public MidiPorts {
 public:
  std::vector<juce::MidiDeviceInfo> Available() override;
  std::unique_ptr<Connection> Open(const juce::String& id, Receive receive) override;

 private:
  const juce::MidiDeviceListConnection changes_ =
      juce::MidiDeviceListConnection::make([this] { on_change(); });
};

}  // namespace audio

#endif
