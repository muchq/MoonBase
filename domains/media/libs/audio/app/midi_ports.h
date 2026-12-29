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
    // Not once the device has gone, even if it is back.
    virtual bool alive() const = 0;
  };

  virtual ~MidiPorts() = default;

  virtual std::vector<juce::MidiDeviceInfo> Available() = 0;
  // Null if it can't be opened.
  virtual std::unique_ptr<Connection> Open(const juce::String& id, Receive receive) = 0;

  // One has come or gone.
  std::function<void()> on_change = [] {};
};

class SystemMidi final : public MidiPorts, private juce::AsyncUpdater {
 public:
  ~SystemMidi() override { cancelPendingUpdate(); }

  std::vector<juce::MidiDeviceInfo> Available() override;
  std::unique_ptr<Connection> Open(const juce::String& id, Receive receive) override;

 private:
  // Later, as it closes the port that is calling.
  void handleAsyncUpdate() override { on_change(); }

  const juce::MidiDeviceListConnection changes_ =
      juce::MidiDeviceListConnection::make([this] { on_change(); });
};

}  // namespace audio

#endif
