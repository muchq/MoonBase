#ifndef DOMAINS_MEDIA_LIBS_AUDIO_DSP_LADDER_H
#define DOMAINS_MEDIA_LIBS_AUDIO_DSP_LADDER_H

#include <array>
#include <cstddef>

#include "domains/media/libs/audio/dsp/filter.h"
#include "domains/media/libs/audio/dsp/smoothing.h"

namespace audio {

struct LadderSettings {
  FilterType type = FilterType::kLowPass;  // All but a notch.
  FilterSlope slope = FilterSlope::k24;    // Up to 24, for it has four poles.
  float cutoff_hz = 1000.0f;
  float resonance = 0.0f;  // 0..1, where it sings by itself.
  float drive_db = 0.0f;   // Into it.

  bool operator==(const LadderSettings&) const = default;
};

// Four poles in a row with their output fed back, after the transistor ladders of old
// synths. Every stage saturates, so a loud sound gets thicker, squashes the resonance
// and keeps it from running away. Resonance thins the lows, though only half as much
// as it did in those.
//
// Filter is the clean one. This runs at twice the rate, to alias less, and a few
// samples late.
class Ladder {
 public:
  // Forgets the sound so far, and takes up the next type and slope at once.
  void Reset() { *this = {}; }
  // The next sample. `smoothing` is how much of a change of type or slope to cover in
  // each, so that neither clicks.
  float Process(float in, const LadderSettings& settings, float sample_rate, float smoothing);

  // The gain at `hz` of a sound too quiet to saturate it, for drawing the curve.
  static float Magnitude(float hz, const LadderSettings& settings);

 private:
  float Step(float in, float g, float feedback);

  std::array<float, 4> stages_{};
  std::array<Smoothed, 5> taps_;  // How much of its input and each stage is heard.
  Smoothed fullness_;
  std::array<float, 4> ins_{};   // The last few, the newest first.
  std::array<float, 7> outs_{};  // At twice the rate.
  bool snap_ = true;
};

}  // namespace audio

#endif
