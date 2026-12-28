#ifndef DOMAINS_MEDIA_LIBS_AUDIO_PLUGIN_EFFECT_H
#define DOMAINS_MEDIA_LIBS_AUDIO_PLUGIN_EFFECT_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <vector>

#include "domains/media/libs/audio/plugin/plugin.h"
#include "domains/media/libs/audio/presets/presets.h"

namespace audio {

// The side of an effect that faces the host: mono or stereo in and the same out, and
// a bypass that lines up with the sound and fades. JUCE's Audio Unit calls reset as a
// bypass starts, so there it begins with silence. An effect fills in the rest.
class Effect : public Plugin {
 public:
  Effect(const juce::String& name, juce::AudioProcessorValueTreeState::ParameterLayout parameters,
         const std::vector<FactorySound>& factory);

  bool isBusesLayoutSupported(const BusesLayout& layout) const final;
  void prepareToPlay(double sample_rate, int) final;
  void reset() final;
  void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer&) final {
    Play(audio, false);
  }
  using AudioProcessor::processBlock;
  void processBlockBypassed(juce::AudioBuffer<float>& audio, juce::MidiBuffer&) final {
    Play(audio, true);
  }
  using AudioProcessor::processBlockBypassed;

  bool acceptsMidi() const final { return false; }
  double getTailLengthSeconds() const override;

 private:
  static constexpr int kMost = 64;  // Samples at a time.

  // Returns how many samples later a sound comes out.
  virtual int Prepare(float sample_rate) = 0;
  // At once, forgetting any sound.
  virtual void Silence() = 0;

  // The rest run on the audio thread, so they never allocate or lock. Every block
  // starts with this, which is the time to read the parameters.
  virtual void StartBlock() = 0;
  // In place, on finite numbers. In mono both sides are the same, and only the left
  // is heard. It runs during a bypass too.
  virtual void Process(float* left, float* right, int samples) = 0;

  void Play(juce::AudioBuffer<float>& audio, bool bypassed);

  using Sides = std::array<std::array<float, kMost>, 2>;
  Sides dry_{};
  Sides wet_{};
  std::vector<std::array<float, 2>> delay_;  // Of the input, for a bypass.
  size_t next_ = 0;
  float share_ = 1.0f;  // Of the effect in what is heard, for fading a bypass.
  float fade_ = 1.0f;   // Of that, in a sample.
};

}  // namespace audio

#endif
