#ifndef DOMAINS_MEDIA_LIBS_AUDIO_PLUGIN_EFFECT_H
#define DOMAINS_MEDIA_LIBS_AUDIO_PLUGIN_EFFECT_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <vector>

#include "domains/media/libs/audio/plugin/plugin.h"

namespace audio {

// The side of an effect that faces the host: mono or stereo in and the same out,
// late by as much as the host is told. An effect fills in the rest.
class Effect : public Plugin {
 public:
  Effect(const juce::String& name, juce::AudioProcessorValueTreeState::ParameterLayout parameters,
         const std::vector<FactorySound>& factory);

  bool isBusesLayoutSupported(const BusesLayout& layout) const final;
  void prepareToPlay(double sample_rate, int) final {
    setLatencySamples(Prepare(static_cast<float>(sample_rate)));
  }
  // From any thread, so it only leaves word for the next block.
  void reset() final { reset_ = true; }
  void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer&) final {
    Process(audio, false);
  }
  using AudioProcessor::processBlock;
  void processBlockBypassed(juce::AudioBuffer<float>& audio, juce::MidiBuffer&) final {
    Process(audio, true);
  }
  using AudioProcessor::processBlockBypassed;

  bool acceptsMidi() const final { return false; }

 private:
  // Returns how many samples late the sound will come out.
  virtual int Prepare(float sample_rate) = 0;
  // At once, forgetting what came in.
  virtual void Silence() = 0;
  // In place, on the audio thread, so it never allocates or locks. `right` is null
  // for mono. Bypassed, the sound comes out as it went in, and just as late.
  virtual void Process(float* left, float* right, int samples, bool bypassed) = 0;

  void Process(juce::AudioBuffer<float>& audio, bool bypassed);

  std::atomic<bool> reset_{false};
};

}  // namespace audio

#endif
