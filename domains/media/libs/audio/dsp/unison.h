#ifndef DOMAINS_MEDIA_LIBS_AUDIO_DSP_UNISON_H
#define DOMAINS_MEDIA_LIBS_AUDIO_DSP_UNISON_H

#include <array>

#include "domains/media/libs/audio/dsp/copies.h"
#include "domains/media/libs/audio/dsp/oscillator.h"

namespace audio {

// Several copies of an oscillator, each a little out of tune with the rest. They
// are about as loud together as one is alone.
class Unison {
 public:
  // Every note then starts the same. Of two that play together, one has to be
  // `mirrored`, or they would be one sound in mono and not a wide one in stereo.
  void Reset(bool mirrored = false);
  // `cents` is how far the outermost copies are from the note, one each way.
  // One copy is a bare oscillator. More or fewer fade in or out by `smoothing`.
  float Next(Wave wave, float increment, float width, int copies, float cents, float smoothing);

 private:
  std::array<Oscillator, kMostCopies> oscillators_;
  std::array<float, kMostCopies> gains_{};
  bool snap_ = true;
};

}  // namespace audio

#endif
