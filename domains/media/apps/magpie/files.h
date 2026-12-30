#ifndef DOMAINS_MEDIA_APPS_MAGPIE_FILES_H
#define DOMAINS_MEDIA_APPS_MAGPIE_FILES_H

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

#include "domains/media/apps/magpie/recording.h"

namespace magpie {

// More than this is refused, as a project has to carry it.
inline constexpr size_t kLargestFile = 32u << 20;
inline constexpr int kLongest = 60;  // Seconds.

struct Decoded {
  Samples samples;
  std::string problem;  // What to tell the player, or nothing if it worked.
};

// What is in a WAV or AIFF file, whatever it is called: samples of 8 to 32 bits, or floats, and
// the first two channels. One that was cut short plays as far as it goes. Never on the audio
// thread.
Decoded Decode(std::span<const std::uint8_t> file);

}  // namespace magpie

#endif
