#ifndef DOMAINS_MEDIA_LIBS_ENGINE_SOUND_H
#define DOMAINS_MEDIA_LIBS_ENGINE_SOUND_H

#include <juce_core/juce_core.h>

#include "domains/media/libs/engine/timeline.h"

namespace engine {

// A piece of a sound file in a song. It is as fast as it was recorded, whatever the tempo, so if
// its file has less than `length` the rest is silent, or the file goes round.
struct Sound {
  juce::File file;
  Tick at = 0, length = 0;
  double from = 0.0;  // Where in the file it begins, in seconds.
  bool repeats = false;

  bool operator==(const Sound&) const = default;
};

}  // namespace engine

#endif
