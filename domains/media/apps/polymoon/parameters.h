#ifndef DOMAINS_MEDIA_APPS_POLYMOON_PARAMETERS_H
#define DOMAINS_MEDIA_APPS_POLYMOON_PARAMETERS_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <utility>

#include "domains/media/apps/polymoon/patch.h"
#include "domains/media/libs/audio/plugin/depths.h"

namespace polymoon {

juce::AudioProcessorValueTreeState::ParameterLayout CreateParameters();

// Reads the current settings, which must outlive it. Looking a parameter up is
// slow, so it does that once.
class PatchReader {
 public:
  explicit PatchReader(const juce::AudioProcessorValueTreeState& state);

  // Safe on any thread: it takes no lock and allocates nothing.
  Patch Read() const;

 private:
  using Value = const std::atomic<float>*;
  using Contours = std::array<std::pair<Value, float Contour::*>, 4>;

  Value wave_;
  Value second_wave_;
  Value unison_;
  Value filter_type_;
  Value filter_slope_;
  Value shape_;
  Value sync_;
  Value retrigger_;
  Value level_;
  std::array<std::pair<Value, float Patch::*>, 15> controls_;
  Contours loudness_;
  Contours second_;
  audio::DepthReader<kSources, kRoutes> depths_;
};

}  // namespace polymoon

#endif
