#include "domains/media/libs/audio/plugin/plugin.h"

#include <utility>

namespace audio {

Plugin::Plugin(const BusesProperties& buses, const juce::String& name,
               juce::AudioProcessorValueTreeState::ParameterLayout parameters,
               const std::vector<FactorySound>& factory, Chances chances)
    : AudioProcessor(buses),
      name_(name),
      state_(*this, nullptr, name, std::move(parameters)),
      presets_(state_, factory, Presets::DefaultFolder(name), std::move(chances)) {}

void Plugin::getStateInformation(juce::MemoryBlock& dest) {
  copyXmlToBinary(*presets_.Session(), dest);
}

void Plugin::setStateInformation(const void* data, int size) {
  if (const auto xml = getXmlFromBinary(data, size)) presets_.Restore(*xml);
}

}  // namespace audio
