#include "domains/media/apps/quokka/parameters.h"

#include "domains/media/libs/audio/plugin/parameters.h"

namespace quokka {

juce::AudioProcessorValueTreeState::ParameterLayout CreateParameters() {
  const audio::LimiterSettings initial;
  juce::AudioProcessorValueTreeState::ParameterLayout layout;
  layout.add(audio::Float(id::kThreshold, "Threshold", {-30.0f, 0.0f, -12.0f}, initial.threshold_db,
                          audio::kDecibels),
             audio::Float(id::kCeiling, "Ceiling", {-12.0f, 0.0f, -4.0f}, initial.ceiling_db,
                          audio::kDecibels),
             audio::FloatOn(id::kRelease, "Release", audio::Ratios(0.001f, 1.0f), initial.release_s,
                            audio::kSeconds),
             audio::Choice(id::kAuto, "Auto", {"Off", "On"}, initial.automatic ? 1 : 0));
  return layout;
}

const std::vector<audio::FactorySound>& FactorySounds() {
  static const std::vector<audio::FactorySound> kSounds{
      {"Init", {}},
      {"Barely There", {{id::kThreshold, -3.0f}}},
      {"Streaming Master", {{id::kThreshold, -6.0f}}},
      {"Loud Master", {{id::kThreshold, -10.0f}, {id::kCeiling, -0.5f}}},
      {"Drum Bus", {{id::kThreshold, -8.0f}, {id::kRelease, 0.06f}, {id::kAuto, 0.0f}}},
      {"Safety Net", {{id::kCeiling, -3.0f}, {id::kThreshold, -3.0f}}},
      {"Pancake", {{id::kThreshold, -24.0f}, {id::kRelease, 0.02f}, {id::kAuto, 0.0f}}},
  };
  return kSounds;
}

SettingsReader::SettingsReader(const juce::AudioProcessorValueTreeState& state)
    : threshold_(*state.getRawParameterValue(id::kThreshold)),
      ceiling_(*state.getRawParameterValue(id::kCeiling)),
      release_(*state.getRawParameterValue(id::kRelease)),
      auto_(*state.getRawParameterValue(id::kAuto)) {}

audio::LimiterSettings SettingsReader::Read() const {
  return {.threshold_db = threshold_,
          .ceiling_db = ceiling_,
          .release_s = release_,
          .automatic = auto_ >= 0.5f};
}

}  // namespace quokka
