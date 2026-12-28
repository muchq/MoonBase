#include "domains/media/apps/trucks/shell.h"

#include <algorithm>
#include <cmath>
#include <numbers>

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

constexpr int kTuneEvery = 16;  // Samples.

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
  const auto ratios = Modes(material);
  for (size_t i = 0; i < modes_.size(); ++i) {
    Mode& mode = modes_[i];
    const float at = i < ratios.size() ? hz * ratios[i] : 0.0f;
    if (at < 10.0f || at > std::min(20000.0f, 0.42f * sample_rate)) {
      mode = {};
      continue;
    }
    const float root = std::sqrt(ratios[i]);
    const float ring = std::max(ring_s, 0.001f) / root;
    // tan stretches the damping of a high mode, which this puts back.
    const float turn = std::numbers::pi_v<float> * at / sample_rate;
    const float squeeze = std::sin(2.0f * turn) / 2.0f;
    constexpr float kDecades = 3.0f * std::numbers::ln10_v<float>;  // 60 dB.
    mode.pitch = audio::Poles::Pitch(at, sample_rate);
    mode.damping = std::min(kDecades / (ring * sample_rate * squeeze), 2.0f);
    mode.gain = 1.0f / (root * squeeze * sample_rate *
                        std::sqrt(2.0f * std::min(ring, kStrike) / 48000.0f));
  }
}

float Shell::Next(float in, Material material, float hz, float ring_s, float sample_rate) {
  if (until_tuned_-- <= 0) {
    Tune(material, hz, ring_s, sample_rate);
    until_tuned_ = kTuneEvery - 1;
  }
  float sum = 0.0f;
  // On the way in, so that what already rings is as loud at a new pitch.
  for (Mode& mode : modes_)
    if (mode.gain > 0.0f) sum += mode.poles.Next(mode.gain * in, mode.pitch, mode.damping).band;
  // A steady tone at one of its modes would otherwise build up without end.
  return std::tanh(sum);
}

}  // namespace trucks
