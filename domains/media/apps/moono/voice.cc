#include "domains/media/apps/moono/voice.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace moono {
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

// The LFO, between -1 and 1. The triangle starts from 0, going up.
float Swing(LfoShape shape, float phase, float held) {
  switch (shape) {
    case LfoShape::kTriangle:
      return WaveShape(Wave::kTriangle, phase < 0.75f ? phase + 0.25f : phase - 0.75f, 0.5f);
    case LfoShape::kSquare:
      return WaveShape(Wave::kPulse, phase, 0.5f);
    case LfoShape::kSawUp:
      return WaveShape(Wave::kSaw, phase, 0.5f);
    case LfoShape::kSawDown:
      return -WaveShape(Wave::kSaw, phase, 0.5f);
    case LfoShape::kRandom:
      return held;
  }
  return 0.0f;
}

}  // namespace

float WaveShape(Wave wave, double phase, float width) {
  const auto rounded = static_cast<float>(phase);
  switch (wave) {
    case Wave::kSaw:
      return 2.0f * rounded - 1.0f;
    case Wave::kPulse:  // Rounding could take the phase over the width.
      return phase < static_cast<double>(width) ? 1.0f : -1.0f;
    case Wave::kTriangle:
      return 1.0f - 4.0f * std::abs(rounded - 0.5f);
    case Wave::kSine:
      return std::sin(2.0f * kPi * rounded);
  }
  return 0.0f;
}

void Oscillator::Reset() { *this = {}; }

void Oscillator::Step(float height, float ago) {
  // PolyBLEP: the difference between a hard step and a band-limited one, on the
  // samples either side of it.
  held_ += height / 2.0f * ago * ago;
  correction_ -= height / 2.0f * (1.0f - ago) * (1.0f - ago);
}

float Oscillator::Next(Wave wave, float increment, float width) {
  correction_ = 0.0f;
  const double end = phase_ + static_cast<double>(increment);
  if (wave == Wave::kPulse) {
    // The pulse is high while the phase is behind the width. Both move, so
    // either can overtake the other, anywhere between two samples.
    const auto before = static_cast<float>(phase_ - static_cast<double>(width_));
    const auto after = static_cast<float>(end - static_cast<double>(width));
    if ((before < 0.0f) != (after < 0.0f))
      Step(before < 0.0f ? -2.0f : 2.0f, after / (after - before));
  }
  phase_ = end;
  width_ = width;
  if (end >= 1.0) {
    phase_ -= 1.0;
    const float ago = static_cast<float>(phase_) / increment;
    if (wave == Wave::kSaw) Step(-2.0f, ago);
    if (wave == Wave::kPulse) Step(2.0f, ago);
  }
  // A pulse that isn't even has an average. Taking it off keeps notes from
  // thumping.
  const float average = wave == Wave::kPulse ? 2.0f * width - 1.0f : 0.0f;
  return std::exchange(held_, WaveShape(wave, phase_, width) - average + correction_);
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

float Lfo::Draw() {
  constexpr auto kMost = static_cast<float>(std::minstd_rand::max());
  return 2.0f * static_cast<float>(random_()) / kMost - 1.0f;
}

float Lfo::Next(const Patch& patch, float sample_rate, float smoothing) {
  phase_ += static_cast<double>(patch.lfo_hz) / static_cast<double>(sample_rate);
  if (phase_ >= 1.0) {
    phase_ -= 1.0;
    held_ = Draw();
  }
  const float shape = Swing(patch.lfo_shape, phase(), held_);
  // No slope moves this far in a sample, so it is a jump. The rest is untouched.
  constexpr float kJump = 0.02f;
  if (std::abs(shape - shape_) > kJump) behind_ += shape_ - shape;
  shape_ = shape;
  behind_ -= smoothing * behind_;
  return std::clamp(shape + behind_, -1.0f, 1.0f);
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

void Voice::NoteOn(int note, float velocity, bool glide) {
  NoteOff(note);
  const bool legato = held_count_ > 0;
  held_[static_cast<size_t>(held_count_++)] = static_cast<std::uint8_t>(note);
  GlideTo(note);
  velocity_ = velocity;
  if (!legato && !(glide && pitched_)) glide_ = 0.0f;
  pitched_ = true;
  if (legato) return;
  if (idle()) {
    oscillator_.Reset();
    sub_.Reset();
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
  pitched_ = false;
  envelope_.Reset();
}

const Depths& SmoothedDepths::Next(const Depths& target, float coefficient) {
  for (const auto depth : {&Depths::tune_semitones, &Depths::pulse_width, &Depths::cutoff_octaves,
                           &Depths::resonance, &Depths::level_db, &Depths::sub_level})
    value_.*depth += coefficient * (target.*depth - value_.*depth);
  return value_;
}

float Voice::Next(const Patch& patch) {
  const float lfo = lfo_.Next(patch, sample_rate_, smoothing_);
  if (idle()) return 0.0f;

  const float cutoff_log2 = std::log2(patch.cutoff_hz);
  const float gain = patch.level * velocity_;
  if (snap_controls_) {
    snap_controls_ = false;
    tune_.Snap(patch.tune_semitones);
    pulse_width_.Snap(patch.pulse_width);
    sub_level_.Snap(patch.sub_level);
    cutoff_log2_.Snap(cutoff_log2);
    resonance_.Snap(patch.resonance);
    gain_.Snap(gain);
    lfo_depths_.Snap(patch.lfo);
    envelope_depths_.Snap(patch.envelope);
  }

  const float envelope = envelope_.Next(patch, sample_rate_);
  const Depths& by_lfo = lfo_depths_.Next(patch.lfo, smoothing_);
  const Depths& by_envelope = envelope_depths_.Next(patch.envelope, smoothing_);
  const auto moved = [&](float Depths::*depth) {
    return lfo * by_lfo.*depth + envelope * by_envelope.*depth;
  };

  glide_ -= Approach(patch.glide_s, 0.01f, sample_rate_) * glide_;
  const float note = pitch_ + glide_ + bend_semitones_ +
                     tune_.Next(patch.tune_semitones, smoothing_) + moved(&Depths::tune_semitones);
  const float increment = std::min(440.0f * std::exp2((note - 69.0f) / 12.0f) / sample_rate_, 0.5f);
  const float width = std::clamp(
      pulse_width_.Next(patch.pulse_width, smoothing_) + moved(&Depths::pulse_width), 0.5f, 0.95f);
  const float sub_level = std::clamp(
      sub_level_.Next(patch.sub_level, smoothing_) + moved(&Depths::sub_level), 0.0f, 1.0f);
  // Changing how fast its phase moves, and not the phase, keeps a new octave
  // from clicking.
  const float sub = sub_.Next(patch.sub_wave, std::ldexp(increment, -patch.sub_octave), 0.5f);
  const float raw = oscillator_.Next(patch.wave, increment, width) + sub_level * sub;

  const float cutoff =
      std::exp2(cutoff_log2_.Next(cutoff_log2, smoothing_) + moved(&Depths::cutoff_octaves));
  // LowPass holds both to its own range.
  const float filtered = filter_.Process(
      raw, std::min(cutoff, 20000.0f),
      resonance_.Next(patch.resonance, smoothing_) + moved(&Depths::resonance), sample_rate_);
  const float loudness = std::min(
      gain_.Next(gain, smoothing_) * std::pow(10.0f, moved(&Depths::level_db) / 20.0f), 1.0f);
  // tanh bounds the resonant peak, which can reach 20 dB.
  return std::tanh(filtered) * envelope * loudness;
}

}  // namespace moono
