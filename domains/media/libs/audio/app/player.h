#ifndef DOMAINS_MEDIA_LIBS_AUDIO_APP_PLAYER_H
#define DOMAINS_MEDIA_LIBS_AUDIO_APP_PLAYER_H

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>

#include <functional>
#include <map>
#include <memory>
#include <vector>

#include "domains/media/libs/audio/app/midi_ports.h"

namespace audio {

// What a host does for a synth, for one that is on its own: sound out, MIDI in, and
// remembering the sound. It never opens an audio input. Message thread only, but for the MIDI.
class Player final : private juce::ChangeListener,
                     private juce::MidiKeyboardState::Listener,
                     private juce::Timer {
 public:
  // Starts as `file` was left. The synth and the ports must outlive this. Without `outputs`,
  // the system's.
  Player(juce::AudioProcessor& synth, MidiPorts& ports, const juce::File& file,
         std::unique_ptr<juce::AudioIODeviceType> outputs = nullptr);
  // Saves.
  ~Player() override;

  juce::AudioProcessor& synth() { return synth_; }
  // What is held, wherever it is played. The keys on the screen play this.
  juce::MidiKeyboardState& keyboard() { return keyboard_; }

  // An output or an input has changed, or what there are of them.
  std::function<void()> on_change = [] {};

  juce::StringArray Outputs() const;
  // The one that plays, or nothing if none does.
  juce::String Playing() const;
  // What the player chose, or nothing for the system's. It is kept for when it comes back.
  const juce::String& output() const { return output_; }
  void SetOutput(const juce::String& name);

  double SampleRate() const;
  std::vector<int> BufferSizes() const;  // In samples.
  int BufferSize() const;
  void SetBufferSize(int samples);

  struct Input {
    juce::String name;
    bool on;    // Unless the player turned it off.
    bool open;  // Or something else has it.
  };
  // A new one starts on.
  std::vector<Input> Inputs();
  void SetInput(const juce::String& name, bool on);

  void Save();

 private:
  juce::String Wanted() const;
  void OpenOutput();
  void OpenInputs();
  void Receive(const juce::MidiMessage& message);
  // Of every key, the pedal and the wheels, as whatever holds them may be gone.
  void LetGo();

  void changeListenerCallback(juce::ChangeBroadcaster*) override;
  void handleNoteOn(juce::MidiKeyboardState*, int channel, int note, float velocity) override;
  void handleNoteOff(juce::MidiKeyboardState*, int channel, int note, float velocity) override;
  void timerCallback() override { Save(); }

  juce::AudioProcessor& synth_;
  MidiPorts& ports_;
  juce::PropertiesFile file_;
  juce::String output_;
  int buffer_ = 0;  // Or 0 for the output's own.
  juce::StringArray off_;

  juce::AudioDeviceManager devices_;
  juce::AudioProcessorPlayer player_;
  juce::MidiKeyboardState keyboard_;
  juce::StringArray outputs_;                                              // As they were last.
  std::map<juce::String, std::unique_ptr<MidiPorts::Connection>> inputs_;  // By ID.
};

}  // namespace audio

#endif
