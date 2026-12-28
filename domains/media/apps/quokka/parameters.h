#ifndef DOMAINS_MEDIA_APPS_QUOKKA_PARAMETERS_H
#define DOMAINS_MEDIA_APPS_QUOKKA_PARAMETERS_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <vector>

#include "domains/media/libs/audio/dsp/limiter.h"
#include "domains/media/libs/audio/presets/presets.h"

namespace quokka {

// Never change one: projects and presets are saved by them.
namespace id {
inline constexpr char kThreshold[] = "threshold";
inline constexpr char kCeiling[] = "ceiling";
inline constexpr char kRelease[] = "release";
inline constexpr char kAuto[] = "auto";
}  // namespace id

juce::AudioProcessorValueTreeState::ParameterLayout CreateParameters();
const std::vector<audio::FactorySound>& FactorySounds();

// Reads them. Looking one up is slow, so it does that once.
class SettingsReader {
 public:
  explicit SettingsReader(const juce::AudioProcessorValueTreeState& state);
  // Safe on any thread: it takes no lock and allocates nothing.
  audio::LimiterSettings Read() const;

 private:
  const std::atomic<float>&threshold_, &ceiling_, &release_, &auto_;
};

}  // namespace quokka

#endif
