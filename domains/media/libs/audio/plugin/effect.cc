#include "domains/media/libs/audio/plugin/effect.h"

#include <utility>

namespace audio {

Effect::Effect(const juce::String& name,
               juce::AudioProcessorValueTreeState::ParameterLayout parameters,
               const std::vector<FactorySound>& factory)
    : Plugin(BusesProperties()
                 .withInput("Input", juce::AudioChannelSet::stereo())
                 .withOutput("Output", juce::AudioChannelSet::stereo()),
             name, std::move(parameters), factory) {}

bool Effect::isBusesLayoutSupported(const BusesLayout& layout) const {
  const auto out = layout.getMainOutputChannelSet();
  return out == layout.getMainInputChannelSet() &&
         (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}

void Effect::Process(juce::AudioBuffer<float>& audio, bool bypassed) {
  const juce::ScopedNoDenormals no_denormals;
  // An Audio Unit is reset as its bypass begins, and silence there would be a gap.
  if (reset_.exchange(false) && !bypassed) Silence();
  if (audio.getNumChannels() == 0) return;
  Process(audio.getWritePointer(0), audio.getNumChannels() > 1 ? audio.getWritePointer(1) : nullptr,
          audio.getNumSamples(), bypassed);
}

}  // namespace audio
