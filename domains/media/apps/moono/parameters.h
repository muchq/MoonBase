#ifndef DOMAINS_MEDIA_APPS_MOONO_PARAMETERS_H
#define DOMAINS_MEDIA_APPS_MOONO_PARAMETERS_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <utility>

#include "domains/media/apps/moono/patch.h"
#include "domains/media/libs/audio/plugin/depths.h"

namespace moono {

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
  Value wave_;
  Value unison_;
  Value sub_shape_;
  Value sub_octave_;
  Value glide_mode_;
  Value retrigger_;
  Value filter_type_;
  Value filter_slope_;
  Value shape_;
  Value sync_;
  Value level_;
  std::array<std::pair<Value, float Patch::*>, 14> controls_;
  std::array<std::pair<Value, float audio::Envelope::Settings::*>, 4> second_;
  audio::DepthReader<kSources, kRoutes> depths_;
};

}  // namespace moono

#endif
