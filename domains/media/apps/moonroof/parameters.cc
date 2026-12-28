#include "domains/media/apps/moonroof/parameters.h"

#include "domains/media/libs/audio/plugin/parameters.h"

namespace moonroof {

juce::AudioProcessorValueTreeState::ParameterLayout CreateParameters() {
  constexpr float kStep = 0.1f;  // Decibels.
  return {
      // The same to begin with, so that adding it to a mix changes no level.
      audio::FloatOn(id::kThreshold, "Threshold", {-30.0f, 0.0f, kStep}, -1.0f, audio::kDecibels),
      // Where streaming services want it.
      audio::FloatOn(id::kCeiling, "Ceiling", {-12.0f, 0.0f, kStep}, -1.0f, audio::kDecibels),
      audio::Choice(id::kMode, "Release Mode", {"Auto", "Manual"}, 0),
      audio::FloatOn(id::kRelease, "Release Time", audio::Ratios(0.001f, 1.0f), 0.1f,
                     audio::kSeconds),
  };
}

SettingsReader::SettingsReader(const juce::AudioProcessorValueTreeState& state)
    : threshold_(state.getRawParameterValue(id::kThreshold)),
      ceiling_(state.getRawParameterValue(id::kCeiling)),
      mode_(state.getRawParameterValue(id::kMode)),
      release_(state.getRawParameterValue(id::kRelease)) {}

audio::LimiterSettings SettingsReader::Read() const {
  return {.threshold_db = *threshold_,
          .ceiling_db = *ceiling_,
          .automatic = juce::roundToInt(mode_->load()) == 0,
          .release_s = *release_};
}

}  // namespace moonroof
