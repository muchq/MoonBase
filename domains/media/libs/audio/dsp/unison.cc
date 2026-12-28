#include "domains/media/libs/audio/dsp/unison.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace audio {
namespace {

// Where a copy's pitch is, from -1 for the lowest to 1 for the highest. The rest are
// neither even nor a mirror image, or their beating would repeat. The middle one of an
// odd number is a tenth of the way up.
float Offset(int copy, int copies) {
  if (copies == 1) return 0.0f;
  const float even = 2.0f * static_cast<float>(copy) / static_cast<float>(copies - 1) - 1.0f;
  return even * std::sqrt(std::abs(even)) + 0.1f * (1.0f - even * even);
}

}  // namespace

void Unison::Reset(int place) {
  // Steps of the golden ratio never bunch up, however many there are. The first copy
  // starts where a bare oscillator does.
  for (size_t i = 0; i < oscillators_.size(); ++i) {
    const double steps = i == 0 ? 0.0 : static_cast<double>(i) + place * kMost;
    oscillators_[i].Reset(std::fmod(steps * std::numbers::phi, 1.0));
  }
  snap_ = true;
}

float Unison::Next(Wave wave, float increment, float width, int copies, float cents,
                   float smoothing) {
  const float loudness = 1.0f / std::sqrt(static_cast<float>(copies));
  // A cent is so little that this is as good as a power of two.
  const float reach = cents * std::numbers::ln2_v<float> / 1200.0f;
  float sum = 0.0f;
  for (int i = 0; i < kMost; ++i) {
    const auto copy = static_cast<size_t>(i);
    const bool on = i < copies;
    const float target = on ? loudness : 0.0f;
    float& gain = gains_[copy];
    gain = snap_ ? target : gain + smoothing * (target - gain);
    if (!on && gain < 1e-4f) continue;  // Too quiet to hear.
    // One that is fading out stays at the top.
    const float offset = Offset(std::min(i, copies - 1), copies);
    const float own = std::min(increment * (1.0f + offset * reach), 0.5f);
    sum += gain * oscillators_[copy].Next(wave, own, width);
  }
  snap_ = false;
  return sum;
}

}  // namespace audio
