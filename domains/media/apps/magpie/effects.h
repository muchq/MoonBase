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

  // How long after a sound its effects are 80 dB down, when the echo now comes from `behind_s` ago.
  static double Tail(const EffectSettings& settings, float behind_s = 0.0f);
  // That long ago, which is still on its way to a new time after a change. 0 with nothing in it.
  float behind_s() const { return fresh_ ? 0.0f : echo_.behind_s(); }

  // Only this allocates.
  void Prepare(float sample_rate);
  // Forgets the sound, and starts at the next settings instead of moving to them.
  void Reset();
  // In place, up to kMost samples.
  void Process(const EffectSettings& settings, float* left, float* right, int samples);

 private:
  using Buffer = std::array<float, static_cast<size_t>(kMost)>;

  // The level of an effect, which moves smoothly, and of what it hears. That fades in when it is
  // turned on, or it would play the start as a click.
  struct Send {
    audio::Smoothed level, heard;
  };

  // Adds what `effect` makes of the sound to it.
  template <typename Effect, typename Settings>
  void Add(Effect& effect, const Settings& settings, float to, Send& send, float* left,
           float* right, int samples);

  audio::Delay echo_;
  audio::Reverb reverb_;
  Send echo_send_, reverb_send_;
  float smoothing_ = 1.0f;
  bool fresh_ = true;
};

}  // namespace magpie

#endif
