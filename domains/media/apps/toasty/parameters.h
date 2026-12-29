#ifndef DOMAINS_MEDIA_APPS_TOASTY_PARAMETERS_H
#define DOMAINS_MEDIA_APPS_TOASTY_PARAMETERS_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <vector>

#include "domains/media/libs/audio/dsp/overdrive.h"
#include "domains/media/libs/audio/presets/presets.h"

namespace toasty {

// Never change one: projects and presets are saved by them.
namespace id {
inline constexpr char kDrive[] = "drive";
inline constexpr char kShape[] = "shape";
inline constexpr char kTone[] = "tone";
inline constexpr char kOutput[] = "output";
inline constexpr char kMix[] = "mix";
}  // namespace id

juce::AudioProcessorValueTreeState::ParameterLayout CreateParameters();
const std::vector<audio::FactorySound>& FactorySounds();

// Reads them. Looking one up is slow, so it does that once.
class SettingsReader {
 public:
  explicit SettingsReader(const juce::AudioProcessorValueTreeState& state);
  // Safe on any thread: it takes no lock and allocates nothing.
  audio::OverdriveSettings Read() const;

 private:
  const std::atomic<float>&drive_, &shape_, &tone_, &output_, &mix_;
};

}  // namespace toasty

#endif
