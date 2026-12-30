#ifndef DOMAINS_MEDIA_LIBS_AUDIO_DSP_EFFECTS_H
#define DOMAINS_MEDIA_LIBS_AUDIO_DSP_EFFECTS_H

#include <algorithm>

#include "domains/media/libs/audio/dsp/delay.h"
#include "domains/media/libs/audio/dsp/reverb.h"
#include "domains/media/libs/audio/dsp/smoothing.h"

namespace audio {

struct EffectsSettings {
  DelaySettings delay{.bypassed = true};
  ReverbSettings reverb{.bypassed = true};
};

// What a synth plays through: a delay, then a reverb. One that is bypassed fades out,
// forgets the sound and stops, so with both off this costs nothing and changes nothing.
class Effects {
 public:
  // Only this allocates.
  void Prepare(float sample_rate);
  // Forgets the sound, and starts at the next settings instead of moving to them.
  void Reset();
  // In place, and within +/- 1 if it came in so. `right` is null for mono.
  void Process(const EffectsSettings& settings, float* left, float* right, int samples);
  // How long one that is on would still sound if it were turned off, or one that has been does.
  float fading_s() const { return static_cast<float>(std::max(delay_.left, reverb_.left)) / rate_; }
  // See Delay.
  float behind_s() const { return delay_.effect.behind_s(); }

 private:
  // One effect, all wet, between a fade of what goes in and another of what comes out. Without
  // the first, one turned on during a note would repeat it from a click.
  template <typename Effect>
  struct Stage {
    Effect effect;
    int left = 0;  // Samples it still runs for once it is off.
    Smoothed in, mix;

    // How many of the samples it played.
    int Process(auto settings, float* left_side, float* right_side, int samples, bool fresh,
                float smoothing, int fade);
  };

  Stage<Delay> delay_;
  Stage<Reverb> reverb_;
  int fade_ = 0;
  bool fresh_ = true;
  float rate_ = 1.0f, smoothing_ = 1.0f;
  Smoothed ceiling_;
};

}  // namespace audio

#endif
