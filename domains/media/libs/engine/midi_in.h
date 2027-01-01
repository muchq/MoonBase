#ifndef DOMAINS_MEDIA_LIBS_ENGINE_MIDI_IN_H
#define DOMAINS_MEDIA_LIBS_ENGINE_MIDI_IN_H

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <atomic>
#include <bitset>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

#include "domains/media/libs/engine/devices.h"
#include "domains/media/libs/engine/midi_ports.h"

namespace engine {

// Plays one instrument from every keyboard at once, plugged in at any time. For the message thread,
// but for the MIDI.
class MidiIn final : private juce::MidiKeyboardState::Listener {
 public:
  // Gets what to play, on channel 1 with the time it came. On any thread, one at a time.
  using Send = std::function<void(const juce::MidiMessage&)>;

  // `ports` must outlive this. `off` has the names of those that the player turned off.
  MidiIn(MidiPorts& ports, juce::StringArray off, Send send);
  ~MidiIn() override;

  // An input has changed, or what there are of them.
  std::function<void()> on_change = [] {};

  // Whether anything has come from an input since the last call, but for what one sends by itself.
  bool TakeReceived() { return received_.exchange(false); }

  // What is held, wherever it is played. Each thing that plays has a channel of its own here, and
  // a note ends once none of them holds it. An app's own keys have those before kFirstInput.
  juce::MidiKeyboardState& keyboard() { return keyboard_; }
  static constexpr int kFirstInput = 3, kLastInput = 16;

  // A new one starts on.
  std::vector<Input> Inputs();
  void TurnOff(juce::StringArray names);  // Only these.
  const juce::StringArray& off() const { return off_; }

  // Plays another instrument from now on. Nothing stays held on the last one. On any thread.
  void SendTo(Send send);

 private:
  void Open();
  // From the input with this channel. On any thread.
  void Receive(int channel, const juce::MidiMessage& message);
  // Lets go of its pedal, but for another's, and of its wheels. One that it moved last goes to
  // where whoever moved it before has it.
  void Rest(int channel);
  void Pass(juce::MidiMessage message);
  void Say(juce::MidiMessage message);  // With `send_lock_` held.

  void handleNoteOn(juce::MidiKeyboardState*, int, int note, float velocity) override;
  void handleNoteOff(juce::MidiKeyboardState*, int, int note, float velocity) override;

  MidiPorts& ports_;
  juce::StringArray off_;
  juce::MidiKeyboardState keyboard_;

  // How an input has moved its pedal and wheels for the instrument that plays now.
  struct Controls {
    struct Wheel {
      int at;
      uint64_t moved = 0;  // The latest is the greatest, or 0 for never.
    };
    bool pedal = false;
    Wheel bend{kStraight}, wheel{0};
  };
  static constexpr int kStraight = 8192;
  std::mutex controls_lock_;                         // Never held while a port closes.
  std::array<Controls, kLastInput + 1> controls_{};  // By channel.
  uint64_t moves_ = 0;

  std::atomic<bool> received_ = false;

  std::mutex send_lock_;  // The last to be taken.
  Send send_;
  // The channels that hold each note that `send_` was told to begin and not to end.
  std::array<std::bitset<kLastInput + 1>, 128> holding_;

  struct Port {
    int channel;
    std::unique_ptr<MidiPorts::Connection> connection;
  };
  std::map<juce::String, Port> inputs_;  // By ID.
};

}  // namespace engine

#endif
