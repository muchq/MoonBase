#ifndef DOMAINS_MEDIA_LIBS_AUDIO_DSP_SMOOTHING_H
#define DOMAINS_MEDIA_LIBS_AUDIO_DSP_SMOOTHING_H

namespace audio {

// How much of the distance to cover each sample to have `remaining` of it left
// after `seconds`.
float Approach(float seconds, float remaining, float sample_rate);

// Follows a target over a few milliseconds, so a moved control never clicks.
class Smoothed {
 public:
  void Snap(float value) { value_ = value; }
  float value() const { return value_; }
  float Next(float target, float coefficient) { return value_ += coefficient * (target - value_); }

 private:
  float value_ = 0.0f;
};

}  // namespace audio

#endif
