#include "domains/media/apps/monosynth/voice.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace monosynth {
namespace {

constexpr float kPi = std::numbers::pi_v<float>;
constexpr float kSilence = 0.001f;  // -60 dB: where decays and releases end.

// How much of the distance to cover each sample to have `remaining` of it left
// after `seconds`.
float Approach(float seconds, float remaining, float sample_rate) {
  const float samples = seconds * sample_rate;
  return samples < 1.0f ? 1.0f : 1.0f - std::exp(std::log(remaining) / samples);
}

// The filter's damping: 2 is no peak, 0 would ring forever.
float Damping(float resonance) { return 2.0f - 1.9f * std::clamp(resonance, 0.0f, 1.0f); }

// PolyBLEP: the difference between a hard step and a band-limited one, for a
// waveform that jumps by -2 at phase 0.
float StepCorrection(float phase, float increment) {
  if (phase < increment) {
    const float t = phase / increment - 1.0f;
    return t * t;
  }
  if (phase > 1.0f - increment) {
    const float t = (phase - 1.0f) / increment + 1.0f;
    return -t * t;
  }
  return 0.0f;
}

float Oscillate(Wave wave, float phase, float increment) {
  const float naive = WaveShape(wave, phase);
  switch (wave) {
    case Wave::kSaw:
      return naive + StepCorrection(phase, increment);
    case Wave::kSquare: {
      const float half = phase < 0.5f ? phase + 0.5f : phase - 0.5f;
      return naive - StepCorrection(phase, increment) + StepCorrection(half, increment);
    }
    case Wave::kTriangle:
      return naive;  // No jumps, so its aliasing is already faint.
  }
  return naive;
}

}  // namespace

float WaveShape(Wave wave, float phase) {
  switch (wave) {
    case Wave::kSaw:
      return 2.0f * phase - 1.0f;
    case Wave::kSquare:
      return phase < 0.5f ? 1.0f : -1.0f;
    case Wave::kTriangle:
      return 1.0f - 4.0f * std::abs(phase - 0.5f);
  }
  return 0.0f;
}

void LowPass::Reset() { band_ = low_ = 0.0f; }

float LowPass::Process(float in, float cutoff_hz, float resonance, float sample_rate) {
  const float g = std::tan(kPi * std::clamp(cutoff_hz / sample_rate, 0.0001f, 0.45f));
  const float k = Damping(resonance);
  const float high = (in - (g + k) * band_ - low_) / (1.0f + g * (g + k));
  const float band = g * high + band_;
  const float low = g * band + low_;
  band_ = g * high + band;
  low_ = g * band + low;
  return low;
}

float LowPass::Magnitude(float hz, float cutoff_hz, float resonance) {
  const float ratio = hz / cutoff_hz;
  return 1.0f / std::hypot(1.0f - ratio * ratio, Damping(resonance) * ratio);
}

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

float Envelope::Next(const Patch& patch, float sample_rate) {
  // Aiming past full level is what makes the attack arrive.
  constexpr float kOvershoot = 1.25f;
  switch (stage_) {
    case Stage::kIdle:
      break;
    case Stage::kAttack:
      level_ +=
          Approach(patch.attack_s, 1.0f - 1.0f / kOvershoot, sample_rate) * (kOvershoot - level_);
      if (level_ >= 1.0f) {
        level_ = 1.0f;
        stage_ = Stage::kDecay;
      }
      break;
    case Stage::kDecay:
      level_ += Approach(patch.decay_s, kSilence, sample_rate) * (patch.sustain - level_);
      break;
    case Stage::kRelease:
      level_ -= Approach(patch.release_s, kSilence, sample_rate) * level_;
      if (level_ <= kSilence) Reset();
      break;
  }
  return level_;
}

void Voice::Prepare(float sample_rate) {
  sample_rate_ = sample_rate;
  smoothing_ = Approach(0.02f, 0.01f, sample_rate);
  Silence();
}

void Voice::GlideTo(int note) {
  const auto pitch = static_cast<float>(note);
  glide_ += pitch_ - pitch;
  pitch_ = pitch;
}

void Voice::NoteOn(int note, float velocity) {
  NoteOff(note);
  const bool legato = held_count_ > 0;
  held_[static_cast<size_t>(held_count_++)] = static_cast<std::uint8_t>(note);
  GlideTo(note);
  velocity_ = velocity;
  if (legato) return;
  glide_ = 0.0f;
  if (idle()) {
    phase_ = 0.0f;
    filter_.Reset();
    snap_controls_ = true;
  }
  envelope_.Gate(true);
}

void Voice::NoteOff(int note) {
  const auto end = held_.begin() + held_count_;
  const auto kept = std::remove(held_.begin(), end, static_cast<std::uint8_t>(note));
  if (kept == end) return;
  if (--held_count_ == 0) {
    envelope_.Gate(false);
  } else {
    GlideTo(held_[static_cast<size_t>(held_count_ - 1)]);
  }
}

void Voice::ReleaseAll() {
  held_count_ = 0;
  envelope_.Gate(false);
}

void Voice::Silence() {
  held_count_ = 0;
  envelope_.Reset();
}

float Voice::Next(const Patch& patch) {
  if (idle()) return 0.0f;

  const float cutoff_log2 = std::log2(patch.cutoff_hz);
  const float gain = patch.level * velocity_;
  if (snap_controls_) {
    snap_controls_ = false;
    cutoff_log2_.Snap(cutoff_log2);
    resonance_.Snap(patch.resonance);
    sweep_octaves_.Snap(patch.sweep_octaves);
    gain_.Snap(gain);
  }

  glide_ -= Approach(patch.glide_s, 0.01f, sample_rate_) * glide_;
  const float hz = 440.0f * std::exp2((pitch_ + glide_ + bend_semitones_ - 69.0f) / 12.0f);
  const float increment = std::min(hz / sample_rate_, 0.5f);
  const float raw = Oscillate(patch.wave, phase_, increment);
  phase_ += increment;
  if (phase_ >= 1.0f) phase_ -= 1.0f;

  const float envelope = envelope_.Next(patch, sample_rate_);
  const float cutoff = std::exp2(cutoff_log2_.Next(cutoff_log2, smoothing_) +
                                 envelope * sweep_octaves_.Next(patch.sweep_octaves, smoothing_));
  const float filtered = filter_.Process(
      raw, std::min(cutoff, 20000.0f), resonance_.Next(patch.resonance, smoothing_), sample_rate_);
  // tanh bounds the resonant peak, which can reach 20 dB.
  return std::tanh(filtered) * envelope * gain_.Next(gain, smoothing_);
}

}  // namespace monosynth
