#ifndef DOMAINS_MEDIA_APPS_MOONROOF_PARAMETERS_H
#define DOMAINS_MEDIA_APPS_MOONROOF_PARAMETERS_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>

#include "domains/media/libs/audio/dsp/limiter.h"

namespace moonroof {

// Saved projects and automation find the controls by these, so they never change.
namespace id {
inline constexpr char kThreshold[] = "threshold";
inline constexpr char kCeiling[] = "ceiling";
inline constexpr char kMode[] = "release_mode";
inline constexpr char kRelease[] = "release";
}  // namespace id

juce::AudioProcessorValueTreeState::ParameterLayout CreateParameters();

// Reads the current settings, which must outlive it. Looking a parameter up is
// slow, so it does that once.
class SettingsReader {
 public:
  explicit SettingsReader(const juce::AudioProcessorValueTreeState& state);

  // Safe on any thread: it takes no lock and allocates nothing.
  audio::LimiterSettings Read() const;

 private:
  using Value = const std::atomic<float>*;
  Value threshold_;
  Value ceiling_;
  Value mode_;
  Value release_;
};

}  // namespace moonroof

#endif
