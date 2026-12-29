#ifndef DOMAINS_MEDIA_LIBS_AUDIO_PLUGIN_INSTRUMENT_H
#define DOMAINS_MEDIA_LIBS_AUDIO_PLUGIN_INSTRUMENT_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <bitset>
#include <vector>

#include "domains/media/libs/audio/dsp/song.h"
#include "domains/media/libs/audio/plugin/plugin.h"

namespace audio {

// The side of a synth that faces the host: notes on their samples, mono or
// stereo out, and a bypass that leaves nothing hanging. A synth fills in the rest.
class Instrument : public Plugin {
 public:
  Instrument(const juce::String& name,
             juce::AudioProcessorValueTreeState::ParameterLayout parameters,
             const std::vector<FactorySound>& factory, Chances chances = {});

  bool isBusesLayoutSupported(const BusesLayout& layout) const final;
  void prepareToPlay(double sample_rate, int) final;
  void reset() final;
  void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) final;
  using AudioProcessor::processBlock;
  void processBlockBypassed(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) final;
  using AudioProcessor::processBlockBypassed;

  bool acceptsMidi() const final { return true; }

 protected:
  // As the block being played starts.
  const Song& song() const { return song_; }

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
  virtual void NoteOn(int note, float velocity) = 0;
  virtual void NoteOff(int note) = 0;
  virtual void ReleaseAll() = 0;
  virtual void Bend(float semitones) = 0;
  // The mod wheel, from 0 to 1.
  virtual void Wheel(float) {}

  void Handle(const juce::MidiMessage& message);
  void Pedal(bool down);
  void AskTheHost();

  Song song_;
  // The sustain pedal, and the keys released while it was down. The synth hears of those as it
  // comes up.
  bool pedal_ = false;
  std::bitset<128> sustained_;
};

}  // namespace audio

#endif
