#ifndef DOMAINS_MEDIA_LIBS_AUDIO_PLUGIN_INSTRUMENT_H
#define DOMAINS_MEDIA_LIBS_AUDIO_PLUGIN_INSTRUMENT_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <bitset>
#include <cstdint>
#include <span>
#include <vector>

#include "domains/media/libs/audio/plugin/plugin.h"

namespace audio {

// The side of a synth that faces the host: notes on their samples, mono or
// stereo out, and a bypass that leaves nothing hanging. A synth fills in the rest.
class Instrument : public Plugin {
 public:
  // `more_outputs` names any after the sound's: one channel each, for a signal that moves
  // something else. A host may turn any of them off.
  Instrument(const juce::String& name,
             juce::AudioProcessorValueTreeState::ParameterLayout parameters,
             const std::vector<FactorySound>& factory, Chances chances = {},
             const juce::StringArray& more_outputs = {});

  bool isBusesLayoutSupported(const BusesLayout& layout) const final;
  void prepareToPlay(double sample_rate, int) final;
  void reset() final;
  void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) final;
  using AudioProcessor::processBlock;
  void processBlockBypassed(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) final;
  using AudioProcessor::processBlockBypassed;

  bool acceptsMidi() const final { return true; }

 protected:
  // Whether nothing of the block being played will be heard. For the audio thread.
  bool bypassed() const { return bypassed_; }

 private:
  virtual void Prepare(float sample_rate) = 0;
  // At once, forgetting any notes.
  virtual void Silence() = 0;

  // The rest run on the audio thread, so they never allocate or lock. Every block
  // starts with this, which is the time to read the parameters.
  virtual void StartBlock() = 0;
  virtual void Render(float* out, int samples) = 0;
  // Unless a synth has more to say, both sides are the same.
  virtual void RenderStereo(float* left, float* right, int samples) {
    Render(left, samples);
    juce::FloatVectorOperations::copy(right, left, samples);
  }
  // The same samples of each output after the sound's, in the order they were named. One
  // that the host has turned off is null. The rest hold silence.
  virtual void RenderMore(std::span<float* const> /*outs*/, int /*samples*/) {}
  // After the last of a block, for one that produces MIDI: what to send, in place of
  // what came in. The buffer can't be counted on to hold more than JUCE's wrappers
  // give it, which is 2048 bytes, without allocating.
  virtual void Send(juce::MidiBuffer&) {}
  virtual void NoteOn(int note, float velocity) = 0;
  virtual void NoteOff(int note) = 0;
  virtual void ReleaseAll() = 0;
  virtual void Bend(float semitones) = 0;
  // The mod wheel, from 0 to 1.
  virtual void Wheel(float) {}

  static BusesProperties Buses(const juce::StringArray& more_outputs);
  void Handle(const juce::MidiMessage& message);
  void Pedal(bool down);

  bool bypassed_ = false;
  // The outputs after the sound's: where each starts in the block, and in what is rendered next.
  std::vector<float*> more_starts_, more_;

  // The sustain pedal, and the keys released while it was down. The synth hears of those as it
  // comes up.
  bool pedal_ = false;
  std::bitset<128> sustained_;
  // When each key was last struck, counted in keys.
  std::array<uint64_t, 128> struck_{};
  uint64_t strikes_ = 0;
};

}  // namespace audio

#endif
