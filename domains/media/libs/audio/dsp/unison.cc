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

// Where in its cycle each copy starts. Found by search: the first two, three and so on
// up to all seven are about as loud as one, in any wave, and unlike their mirror image.
// The first starts where a bare oscillator does.
constexpr std::array<double, Unison::kMost> kStarts = {0.0,  0.231, 0.361, 0.954,
                                                       0.86, 0.283, 0.397};

}  // namespace

void Unison::Reset(bool mirrored) {
  for (size_t i = 0; i < oscillators_.size(); ++i)
    oscillators_[i].Reset(mirrored && i > 0 ? 1.0 - kStarts[i] : kStarts[i]);
  snap_ = true;
}

float Unison::Next(Wave wave, float increment, float width, int copies, float cents,
                   float smoothing) {
  const float loudness = 1.0f / std::sqrt(static_cast<float>(copies));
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
    // A power of two, to within a tenth of a cent for a semitone.
    const float bend = offset * reach;
    const float own = std::min(increment * (1.0f + bend + 0.5f * bend * bend), 0.5f);
    sum += gain * oscillators_[copy].Next(wave, own, width);
  }
  snap_ = false;
  return sum;
}

}  // namespace audio
