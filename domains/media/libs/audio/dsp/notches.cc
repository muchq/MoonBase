#include "domains/media/libs/audio/dsp/notches.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace audio {
namespace {

// As a Ladder is driven, so that changing between them changes neither how loud nor how
// dirty a sound is.
constexpr float kBias = 0.5f;
float Drive(const NotchesSettings& settings) {
  return std::pow(10.0f, std::max(settings.drive_db, 0.0f) / 20.0f);
}

FilterSettings At(const NotchesSettings& settings, size_t i) {
  return {FilterType::kNotch, std::min(settings.slope, FilterSlope::k24),
          settings.cutoff_hz * Notches::kPlaces[i], settings.resonance};
}

}  // namespace

float Notches::Process(float in, const NotchesSettings& settings, float sample_rate,
                       float smoothing) {
  const float drive = Drive(settings);
  float out = drive_.Next(kBias * drive * in) / (kBias * std::pow(drive, 0.4f));
  const float steep =
      steep_.Next(settings.slope == FilterSlope::k12 ? 0.0f : 1.0f, snap_ ? 1.0f : smoothing);
  snap_ = false;
  const float damping = 2.0f - 1.9f * std::clamp(settings.resonance, 0.0f, 1.0f);
  for (size_t i = 0; i < notches_.size(); ++i) {
    const float pitch = Poles::Pitch(settings.cutoff_hz * kPlaces[i], sample_rate);
    const auto cut = [&](Poles& poles, float sample) {
      const auto parts = poles.Next(sample, pitch, damping);
      return parts.low + parts.high;
    };
    const float once = cut(notches_[i][0], out);
    out = std::lerp(once, cut(notches_[i][1], once), steep);
  }
  return out;
}

float Notches::Magnitude(float hz, const NotchesSettings& settings) {
  float gain = std::pow(Drive(settings), 0.6f);
  for (size_t i = 0; i < kPlaces.size(); ++i) gain *= Filter::Magnitude(hz, At(settings, i));
  return gain;
}

}  // namespace audio
