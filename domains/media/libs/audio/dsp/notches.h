#ifndef DOMAINS_MEDIA_LIBS_AUDIO_DSP_NOTCHES_H
#define DOMAINS_MEDIA_LIBS_AUDIO_DSP_NOTCHES_H

#include <array>

#include "domains/media/libs/audio/dsp/distortion.h"
#include "domains/media/libs/audio/dsp/filter.h"
#include "domains/media/libs/audio/dsp/poles.h"
#include "domains/media/libs/audio/dsp/smoothing.h"

namespace audio {

struct NotchesSettings {
  FilterSlope slope = FilterSlope::k12;  // Steeper notches are wider, up to 24.
  float cutoff_hz = 600.0f;              // The lowest. The others keep their distance.
  float resonance = 0.0f;                // 0..1, which narrows them.
  float drive_db = 0.0f;                 // Into them.

  bool operator==(const NotchesSettings&) const = default;
};

// Three notches that move together, for the hollow sweep of a phaser. They have the most
// to take away from a sound with many harmonics, so it can be driven into them.
class Notches {
 public:
  static constexpr std::array<float, 3> kPlaces{1.0f, 2.9f, 7.3f};  // Times the cutoff.

  void Reset() { *this = {}; }
  float Process(float in, const NotchesSettings& settings, float sample_rate, float smoothing);

  // The gain at `hz` of a sound too quiet to saturate, for drawing the curve.
  static float Magnitude(float hz, const NotchesSettings& settings);

 private:
  Saturator drive_;
  std::array<std::array<Poles, 2>, kPlaces.size()> notches_;
  Smoothed steep_;
  bool snap_ = true;
};

}  // namespace audio

#endif
