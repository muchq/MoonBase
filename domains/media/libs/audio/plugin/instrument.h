#ifndef DOMAINS_MEDIA_LIBS_AUDIO_PLUGIN_INSTRUMENT_H
#define DOMAINS_MEDIA_LIBS_AUDIO_PLUGIN_INSTRUMENT_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <vector>

#include "domains/media/libs/audio/dsp/song.h"
#include "domains/media/libs/audio/presets/presets.h"

namespace audio {

// The side of a synth that faces the host: notes on their samples, mono or
// stereo out, a bypass that leaves nothing hanging, and a sound that the project
// keeps. A synth fills in the rest.
class Instrument : public juce::AudioProcessor {
 public:
  // `name` is also what projects and presets are filed under: see Presets.
  Instrument(const juce::String& name,
             juce::AudioProcessorValueTreeState::ParameterLayout parameters,
             const std::vector<FactorySound>& factory);

  const juce::String getName() const final { return name_; }
  bool isBusesLayoutSupported(const BusesLayout& layout) const final;
  void prepareToPlay(double sample_rate, int) final { Prepare(static_cast<float>(sample_rate)); }
  void releaseResources() final {}
  void reset() final { Silence(); }
  void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) final;
  using AudioProcessor::processBlock;
  void processBlockBypassed(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) final;
  using AudioProcessor::processBlockBypassed;

  void getStateInformation(juce::MemoryBlock& dest) final;
  void setStateInformation(const void* data, int size) final;

  bool acceptsMidi() const final { return true; }
  bool producesMidi() const final { return false; }
  bool hasEditor() const final { return true; }
  // Hosts have programs for what Presets does.
  int getNumPrograms() final { return 1; }
  int getCurrentProgram() final { return 0; }
  void setCurrentProgram(int) final {}
  const juce::String getProgramName(int) final { return {}; }
  void changeProgramName(int, const juce::String&) final {}

 protected:
  const juce::AudioProcessorValueTreeState& state() const { return state_; }
  juce::AudioProcessorValueTreeState& state() { return state_; }
  Presets& presets() { return presets_; }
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

  void Handle(const juce::MidiMessage& message);
  void AskTheHost();

  const juce::String name_;
  juce::AudioProcessorValueTreeState state_;
  Presets presets_;
  Song song_;
};

}  // namespace audio

#endif
