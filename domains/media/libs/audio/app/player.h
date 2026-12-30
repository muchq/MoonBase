#ifndef DOMAINS_MEDIA_LIBS_AUDIO_APP_PLAYER_H
#define DOMAINS_MEDIA_LIBS_AUDIO_APP_PLAYER_H

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>

#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include "domains/media/libs/engine/audio_out.h"
#include "domains/media/libs/engine/midi_in.h"

namespace audio {

// What a host does for a synth, for one that is on its own: sound out, MIDI in, and
// remembering the sound. It never opens an audio input. Message thread only, but for the MIDI.
class Player final : private juce::Timer, private juce::AudioProcessorListener {
 public:
  // Starts as `file` was left. The synth and the ports must outlive this. Without `outputs`,
  // the system's.
  Player(juce::AudioProcessor& synth, engine::MidiPorts& ports, const juce::File& file,
         std::unique_ptr<juce::AudioIODeviceType> outputs = nullptr);
  // Saves.
  ~Player() override;

  juce::AudioProcessor& synth() { return synth_; }
  // What is held, wherever it is played: see MidiIn.
  juce::MidiKeyboardState& keyboard() { return in_->keyboard(); }
  static constexpr int kFirstInput = engine::MidiIn::kFirstInput;

  // An output or an input has changed, or what there are of them.
  std::function<void()> on_change = [] {};

  juce::StringArray Outputs() const { return out_->Outputs(); }
  // The one that plays, or nothing if none does.
  juce::String Playing() const { return out_->Playing(); }
  // What the player chose, or nothing for the system's. It is kept for when it comes back.
  const juce::String& output() const { return out_->output(); }
  void SetOutput(const juce::String& name) { out_->Choose(name, out_->buffer()); }

  double SampleRate() const { return out_->SampleRate(); }
  std::vector<int> BufferSizes() const { return out_->BufferSizes(); }  // In samples.
  int BufferSize() const { return out_->BufferSize(); }
  void SetBufferSize(int samples) { out_->Choose(out_->output(), samples); }

  std::vector<engine::Input> Inputs() { return in_->Inputs(); }
  void SetInput(const juce::String& name, bool on);

  void Save();
  // Every so often: saves, and looks for what nothing tells of.
  void Tick();

 private:
  void timerCallback() override { Tick(); }
  // From any thread.
  void audioProcessorParameterChanged(juce::AudioProcessor*, int, float) override {
    changed_ = true;
  }
  void audioProcessorChanged(juce::AudioProcessor*, const ChangeDetails&) override {
    changed_ = true;
  }

  juce::AudioProcessor& synth_;
  juce::PropertiesFile file_;
  std::atomic<bool> changed_{true};  // The sound, since it was last saved.
  // A start loses what was on its way, such as a wheel's return, so each starts from rest.
  class Sound final : public juce::AudioProcessorPlayer {
    void audioDeviceAboutToStart(juce::AudioIODevice* device) override;
  };
  Sound sound_;
  std::optional<engine::AudioOut> out_;
  std::optional<engine::MidiIn> in_;
};

}  // namespace audio

#endif
