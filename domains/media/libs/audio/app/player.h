#ifndef DOMAINS_MEDIA_LIBS_AUDIO_APP_PLAYER_H
#define DOMAINS_MEDIA_LIBS_AUDIO_APP_PLAYER_H

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>

#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <vector>

#include "domains/media/libs/audio/app/midi_ports.h"

namespace audio {

// What a host does for a synth, for one that is on its own: sound out, MIDI in, and
// remembering the sound. It never opens an audio input. Message thread only, but for the MIDI.
class Player final : private juce::ChangeListener, private juce::Timer {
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
  // Every so often: saves, and looks for what nothing tells of.
  void Tick();

 private:
  juce::String Wanted() const;
  void OpenOutput();
  // If there is a better one to play through than what does.
  void FollowOutput();
  void OpenInputs();
  void Receive(const juce::MidiMessage& message);
  // Of every key, the pedal and the wheels, as whatever holds them may be gone.
  void LetGo();

  void changeListenerCallback(juce::ChangeBroadcaster*) override;
  void timerCallback() override { Tick(); }

  juce::AudioProcessor& synth_;
  MidiPorts& ports_;
  juce::PropertiesFile file_;
  juce::String output_;
  int buffer_ = 0;  // Or 0 for the output's own.
  juce::StringArray off_;

  juce::AudioDeviceManager devices_;
  // A start loses what was on its way, such as a wheel's return, so each starts from rest.
  class Output final : public juce::AudioProcessorPlayer {
   public:
    std::atomic<int> beats = 0;  // Moves for as long as it plays.

   private:
    void audioDeviceAboutToStart(juce::AudioIODevice* device) override;
    void audioDeviceIOCallbackWithContext(
        const float* const* in, int ins, float* const* out, int outs, int samples,
        const juce::AudioIODeviceCallbackContext& context) override;
  };
  Output player_;
  int beats_ = 0;  // As they were last.
  juce::MidiKeyboardState keyboard_;
  juce::String wanted_;                                                    // As it was last.
  juce::StringArray outputs_;                                              // As they were last.
  std::map<juce::String, std::unique_ptr<MidiPorts::Connection>> inputs_;  // By ID.
};

}  // namespace audio

#endif
