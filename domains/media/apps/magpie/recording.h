#ifndef DOMAINS_MEDIA_APPS_MAGPIE_RECORDING_H
#define DOMAINS_MEDIA_APPS_MAGPIE_RECORDING_H

#include <cstddef>
#include <vector>

#include "domains/media/libs/audio/dsp/stereo.h"

namespace magpie {

// Sound as it came from a file.
struct Samples {
  std::vector<float> left;
  std::vector<float> right{};  // Empty for mono, or as long as the left.
  float rate = 48000.0f;       // A second.

  bool operator==(const Samples&) const = default;
};

// A sound to play at any pitch. It never changes, so any number of threads can share one.
class Recording {
 public:
  // Slow, and it allocates. Anything that isn't a number becomes silence.
  explicit Recording(Samples samples);

  // The sound at `position`, in samples from the start, for a voice that moves on by `step` of
  // them each time. Whatever is too high to play that fast is left out, so it doesn't alias.
  // Before the start and past the end there is silence.
  audio::Frame At(double position, double step) const;

  size_t size() const { return levels_.front().left.size(); }
  float rate() const { return levels_.front().rate; }
  const Samples& samples() const { return levels_.front(); }

 private:
  // The sound, and then the same at half the rate each time.
  std::vector<Samples> levels_;
};

// What Magpie opens with: something shiny, struck at middle C.
Samples Shiny();

// Turned up, or down, until its loudest sample is at full scale. By 40 dB at most.
Samples AtFullLevel(Samples samples);

}  // namespace magpie

#endif
