#include "domains/media/apps/trucks/shell.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <numeric>

#include "domains/media/libs/audio/dsp/poles.h"

namespace trucks {
namespace {

// Zeros of the Bessel functions.
constexpr std::array kDrum{1.0f, 1.593f, 2.136f, 2.295f, 2.653f, 2.917f, 3.155f, 3.5f};
// Of a plate whose Poisson's ratio is 0.33, about that of bronze.
constexpr std::array kPlate{1.0f, 1.723f, 2.327f, 3.898f, 4.091f, 6.283f, 6.698f, 7.318f};
constexpr std::array kBar{1.0f, 2.757f, 5.404f, 8.933f, 13.344f, 18.638f};
constexpr std::array kCan{1.0f, 2.77f, 3.849f, 5.808f, 9.719f};

// How long a hit of noise has to be, at 48 kHz, for the shell to come out as loud as it
// went in.
constexpr float kStrike = 0.01f;

constexpr float kTunings = 3000.0f;  // A second.

}  // namespace

std::span<const float> Modes(Material material) {
  switch (material) {
    case Material::kDrum:
      return kDrum;
    case Material::kPlate:
      return kPlate;
    case Material::kBar:
      return kBar;
    case Material::kCan:
      return kCan;
  }
  return {};
}

void Shell::Tune(Material material, float hz, float ring_s, float sample_rate) {
  const Tuning tuning{material, hz, ring_s, sample_rate};
  if (tuning == tuning_) return;
  tuning_ = tuning;
  const auto ratios = Modes(material);
  for (size_t i = 0; i < kMostModes; ++i) {
    const float at = i < ratios.size() ? hz * ratios[i] : 0.0f;
    if (at < 10.0f || at > std::min(20000.0f, 0.42f * sample_rate)) {
      band_[i] = low_[i] = gain_[i] = pitch_[i] = 0.0f;
      continue;
    }
    const float root = std::sqrt(ratios[i]);
    const float ring = std::max(ring_s, 0.001f) / root;
    // tan stretches the damping of a high mode, which this puts back.
    const float turn = std::numbers::pi_v<float> * at / sample_rate;
    const float squeeze = std::sin(2.0f * turn) / 2.0f;
    constexpr float kDecades = 3.0f * std::numbers::ln10_v<float>;  // 60 dB.
    const float damping = std::min(kDecades / (ring * sample_rate * squeeze), 2.0f);
    pitch_[i] = audio::Poles::Pitch(at, sample_rate);
    back_[i] = pitch_[i] + damping;
    scale_[i] = 1.0f / (1.0f + pitch_[i] * back_[i]);
    gain_[i] = 1.0f / (root * squeeze * sample_rate *
                       std::sqrt(2.0f * std::min(ring, kStrike) / 48000.0f));
  }
}

float Shell::Next(float in, Material material, float hz, float ring_s, float sample_rate) {
  if (until_tuned_-- <= 0) {
    Tune(material, hz, ring_s, sample_rate);
    until_tuned_ = static_cast<int>(sample_rate / kTunings) - 1;
  }
  Each out;
  for (size_t i = 0; i < kMostModes; ++i) {
    // The gain is on the way in, so that what already rings is as loud at a new pitch.
    const float high = (gain_[i] * in - back_[i] * band_[i] - low_[i]) * scale_[i];
    out[i] = pitch_[i] * high + band_[i];
    const float low = pitch_[i] * out[i] + low_[i];
    band_[i] = pitch_[i] * high + out[i];
    low_[i] = pitch_[i] * out[i] + low;
  }
  // A steady tone at one of its modes would otherwise build up without end.
  return std::tanh(std::accumulate(out.begin(), out.end(), 0.0f));
}

}  // namespace trucks
