#include "domains/media/libs/audio/plugin/plugin.h"

#include <cmath>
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

// What the host doesn't say, or can't mean, stays as it was.
void Plugin::AskForTheSong() {
  song_.position.reset();
  const auto* const host = getPlayHead();
  const auto now = host == nullptr ? juce::nullopt : host->getPosition();
  if (!now) return;
  if (const auto bpm = now->getBpm(); bpm && *bpm >= 1.0 && *bpm <= 1000.0) song_.bpm = *bpm;
  if (const auto time = now->getTimeSignature();
      time && time->numerator > 0 && time->denominator > 0)
    song_.bar = 4.0 * time->numerator / time->denominator;
  constexpr double kLongest = 1e9;
  if (const auto at = now->getPpqPosition(); at && now->getIsPlaying() && std::abs(*at) < kLongest)
    song_.position = *at;
}

}  // namespace audio
