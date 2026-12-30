#ifndef DOMAINS_MEDIA_LIBS_AUDIO_PLUGIN_CHANCES_H
#define DOMAINS_MEDIA_LIBS_AUDIO_PLUGIN_CHANCES_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <vector>

#include "domains/media/libs/audio/dsp/filter.h"
#include "domains/media/libs/audio/presets/randomize.h"

// What synths have in common when they make a new sound at random.
namespace audio {

// The depths of the routes in a table: as deep as a new one starts, and half as deep
// again. Never those from a source to a control in `never`, by their parameters.
template <const auto& kSources, const auto& kRoutes>
std::vector<Chances::Way> WaysOf(const std::vector<juce::String>& never) {
  std::vector<Chances::Way> ways;
  for (const auto& source : kSources)
    for (const auto& route : kRoutes) {
      const char* const id = route.ids[source.index];
      const bool used = std::ranges::find(never, juce::String(id)) == never.end();
      ways.push_back({id, used ? 1.5f * route.starts[source.index] : 0.0f});
    }
  return ways;
}

// The same depths, for sources that chance leaves alone: what the player's hands do.
template <const auto& kSources, const auto& kRoutes>
std::vector<const char*> Keeping(std::vector<const char*> kept) {
  for (const auto& source : kSources)
    for (const auto& route : kRoutes) kept.push_back(route.ids[source.index]);
  return kept;
}

// Mostly smooth.
Chances::Pick ShapeOf(const char* id);
// Mostly free, or else a length to dance to.
Chances::Pick SyncOf(const char* id);
// Mostly off.
Chances::Pick UnisonOf(const char* id);

// Puts the filter where there is something to hear through it, however low or high the
// note. The controls and routes have the same parameters in every synth.
void OpenFilter(Sound& sound, FilterType type);

}  // namespace audio

#endif
