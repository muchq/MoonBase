#ifndef DOMAINS_MEDIA_APPS_MAGPIE_EFFECTS_H
#define DOMAINS_MEDIA_APPS_MAGPIE_EFFECTS_H

#include <array>
#include <cstddef>

#include "domains/media/apps/magpie/patch.h"
#include "domains/media/libs/audio/dsp/delay.h"
#include "domains/media/libs/audio/dsp/reverb.h"
#include "domains/media/libs/audio/dsp/smoothing.h"

namespace magpie {

// An echo, and a reverb of the sound and its echoes. The sound itself goes through as it is, and
// an effect that is at 0 costs nothing.
class Effects {
 public:
  static constexpr int kMost = 64;  // Samples at a time.

  // How long after a sound its effects are 80 dB down.
  static double Tail(const EffectSettings& settings);
  // The same, when the echo may still be on its way from another time.
  double TailNow(const EffectSettings& settings) const;

  // Only this allocates.
  void Prepare(float sample_rate);
  // Forgets the sound, and starts at the next settings instead of moving to them.
  void Reset();
  // In place, up to kMost samples.
  void Process(const EffectSettings& settings, float* left, float* right, int samples);

 private:
  using Buffer = std::array<float, static_cast<size_t>(kMost)>;

  // Adds what `effect` makes of the sound to it, at a level that moves smoothly.
  template <typename Effect, typename Settings>
  void Add(Effect& effect, const Settings& settings, float to, audio::Smoothed& level, float* left,
           float* right, int samples);

  audio::Delay echo_;
  audio::Reverb reverb_;
  audio::Smoothed echo_level_, reverb_level_;
  float smoothing_ = 1.0f;
  bool fresh_ = true;
};

}  // namespace magpie

#endif
