#include "domains/media/libs/audio/dsp/stereo.h"

#include <algorithm>
#include <cmath>

namespace audio {

Frame Pan(float sample, float side) {
  side = std::clamp(side, -1.0f, 1.0f);
  return {sample * std::sqrt(1.0f - side), sample * std::sqrt(1.0f + side)};
}

}  // namespace audio
