#include "domains/media/libs/audio/dsp/envelope.h"

#include "domains/media/libs/audio/dsp/smoothing.h"

namespace audio {
namespace {

constexpr float kSilence = 0.001f;  // -60 dB: where decays and releases end.

}  // namespace

void Envelope::Reset() {
  stage_ = Stage::kIdle;
  level_ = 0.0f;
}

void Envelope::Gate(bool on) {
  if (on) {
    stage_ = Stage::kAttack;
  } else if (stage_ != Stage::kIdle) {
    stage_ = Stage::kRelease;
  }
}

float Envelope::Next(const Settings& settings, float sample_rate) {
  // Aiming past full level is what makes the attack arrive.
  constexpr float kOvershoot = 1.25f;
  switch (stage_) {
    case Stage::kIdle:
      break;
    case Stage::kAttack:
      level_ += Approach(settings.attack_s, 1.0f - 1.0f / kOvershoot, sample_rate) *
                (kOvershoot - level_);
      if (level_ >= 1.0f) {
        level_ = 1.0f;
        stage_ = Stage::kDecay;
      }
      break;
    case Stage::kDecay:
      level_ += Approach(settings.decay_s, kSilence, sample_rate) * (settings.sustain - level_);
      break;
    case Stage::kRelease:
      level_ -= Approach(settings.release_s, kSilence, sample_rate) * level_;
      if (level_ <= kSilence) Reset();
      break;
  }
  return level_;
}

}  // namespace audio
