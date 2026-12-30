#ifndef DOMAINS_MEDIA_APPS_MAGPIE_PARAMETERS_H
#define DOMAINS_MEDIA_APPS_MAGPIE_PARAMETERS_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <utility>

#include "domains/media/apps/magpie/patch.h"
#include "domains/media/libs/audio/dsp/song.h"
#include "domains/media/libs/audio/plugin/depths.h"

namespace magpie {

juce::AudioProcessorValueTreeState::ParameterLayout CreateParameters();

// Reads the current settings, which must outlive it. Looking a parameter up is slow, so it does
// that once.
class PatchReader {
 public:
  explicit PatchReader(const juce::AudioProcessorValueTreeState& state);

  // Safe on any thread: it takes no lock and allocates nothing. An echo in sync keeps to the song.
  Patch Read(const audio::Song& song) const;
  // Without a song to ask, such an echo may be as slow as any.
  Patch Slowest() const;

 private:
  using Value = const std::atomic<float>*;

  size_t EchoNote() const;

  Value loop_;
  Value filter_type_;
  Value level_;
  Value echo_sync_;
  std::array<std::pair<Value, float Patch::*>, 8> controls_;
  std::array<std::pair<Value, float audio::Envelope::Settings::*>, 4> envelope_;
  std::array<std::pair<Value, float EffectSettings::*>, 6> effects_;
  audio::DepthReader<kSources, kRoutes> depths_;
};

}  // namespace magpie

#endif
