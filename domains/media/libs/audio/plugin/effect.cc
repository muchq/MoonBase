#include "domains/media/libs/audio/plugin/effect.h"

#include <algorithm>
#include <utility>

namespace audio {
namespace {

bool MonoOrStereo(const juce::AudioChannelSet& channels) {
  return channels == juce::AudioChannelSet::mono() || channels == juce::AudioChannelSet::stereo();
}

}  // namespace

Effect::BusesProperties Effect::Buses(Sidechain sidechain) {
  const auto stereo = juce::AudioChannelSet::stereo();
  const auto buses = BusesProperties().withInput("Input", stereo).withOutput("Output", stereo);
  // Off until the host asks for it.
  return sidechain == Sidechain::kNone ? buses : buses.withInput("Sidechain", stereo, false);
}

Effect::Effect(const juce::String& name,
               juce::AudioProcessorValueTreeState::ParameterLayout parameters,
               const std::vector<FactorySound>& factory, Sidechain sidechain)
    : Plugin(Buses(sidechain), name, std::move(parameters), factory) {}

bool Effect::isBusesLayoutSupported(const BusesLayout& layout) const {
  const auto out = layout.getMainOutputChannelSet();
  const auto side = layout.getChannelSet(true, 1);  // Disabled if there is no such input.
  return out == layout.getMainInputChannelSet() && MonoOrStereo(out) &&
         (side.isDisabled() || MonoOrStereo(side));
}

void Effect::Process(juce::AudioBuffer<float>& audio, bool bypassed) {
  const juce::ScopedNoDenormals no_denormals;
  // An Audio Unit is reset as its bypass begins, and silence there would be a gap.
  if (reset_.exchange(false) && !bypassed) Silence();
  const int channels = std::min(audio.getNumChannels(), getMainBusNumOutputChannels());
  if (channels == 0) return;
  AskForTheSong();
  // The host puts it after the sound itself.
  const int side = getChannelCountOfBus(true, 1);
  const auto from_side = [&](int channel) {
    const int at = getMainBusNumInputChannels() + channel;
    return channel < side && at < audio.getNumChannels() ? audio.getReadPointer(at) : nullptr;
  };
  Process({.left = audio.getWritePointer(0),
           .right = channels > 1 ? audio.getWritePointer(1) : nullptr,
           .samples = audio.getNumSamples(),
           .bypassed = bypassed,
           .side_left = from_side(0),
           .side_right = from_side(1)});
}

}  // namespace audio
