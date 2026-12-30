#include "domains/media/apps/moono/voice.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace moono {

using audio::Approach;

void Voice::Prepare(float sample_rate) {
  sample_rate_ = sample_rate;
  noise_gain_ = audio::WhiteGain(sample_rate);
  smoothing_ = Approach(0.02f, 0.01f, sample_rate);
  Silence();
}

void Voice::GlideTo(int note) {
  const auto pitch = static_cast<float>(note);
  glide_ += pitch_ - pitch;
  pitch_ = pitch;
}

void Voice::NoteOn(int note, float velocity, bool glide, bool retrigger) {
  NoteOff(note);
  const bool legato = !held_.empty();
  held_.Press(note);
  GlideTo(note);
  velocity_ = velocity;
  if (!legato && !(glide && pitched_)) glide_ = 0.0f;
  pitched_ = true;
  if (legato && !retrigger) return;
  if (idle() || retrigger) {
    cut_ = last_;
    since_cut_ = 0.0f;
    envelope_.Reset();
    second_envelope_.Reset();
    oscillator_.Reset();
    sub_.Reset();
    noise_ = {};  // The same in every note.
    filter_.Reset();
    drive_.Reset();
    snap_controls_ = true;
  }
  envelope_.Gate(true);
  second_envelope_.Gate(true);
}

void Voice::NoteOff(int note) {
  if (!held_.Release(note)) return;
  if (held_.empty()) {
    envelope_.Gate(false);
    second_envelope_.Gate(false);
  } else {
    GlideTo(held_.top());
  }
}

void Voice::ReleaseAll() {
  held_.Clear();
  envelope_.Gate(false);
  second_envelope_.Gate(false);
}

void Voice::Silence() {
  held_.Clear();
  pitched_ = false;
  last_ = cut_ = 0.0f;
  envelope_.Reset();
}

float Voice::Next(const Patch& patch) {
  float lfo = lfo_.Next(patch.lfo_shape, patch.lfo_hz, sample_rate_, smoothing_);
  if (idle()) return last_ = Fade();

  const float cutoff_log2 = std::log2(patch.cutoff_hz);
  const float drive_gain = std::pow(10.0f, patch.drive_db / 20.0f);
  const float gain = patch.level * velocity_;
  if (snap_controls_) {
    snap_controls_ = false;
    lfo = lfo_.Settle(patch.lfo_shape, sample_rate_, smoothing_);
    tune_.Snap(patch.tune_semitones);
    detune_.Snap(patch.detune_cents);
    pulse_width_.Snap(patch.pulse_width);
    sub_level_.Snap(patch.sub_level);
    noise_level_.Snap(patch.noise_level);
    cutoff_log2_.Snap(cutoff_log2);
    resonance_.Snap(patch.resonance);
    key_track_.Snap(patch.key_track);
    drive_gain_.Snap(drive_gain);
    gain_.Snap(gain);
    struck_.Snap(velocity_);
    wheel_now_.Snap(wheel_);
    modulation_.Snap(patch);
  }

  const float envelope =
      envelope_.Next({patch.attack_s, patch.decay_s, patch.sustain, patch.release_s}, sample_rate_);
  // In the order of kSources.
  const std::array levels{lfo, envelope, second_envelope_.Next(patch.second, sample_rate_),
                          struck_.Next(velocity_, smoothing_), wheel_now_.Next(wheel_, smoothing_)};
  modulation_.Follow(patch, smoothing_);
  const auto moved = [&](float Depths::*depth) { return modulation_.Of(depth, levels); };

  glide_ -= Approach(patch.glide_s, 0.01f, sample_rate_) * glide_;
  const float note = pitch_ + glide_ + bend_semitones_ +
                     tune_.Next(patch.tune_semitones, smoothing_) + moved(&Depths::tune_semitones);
  const float increment = std::min(440.0f * std::exp2((note - 69.0f) / 12.0f) / sample_rate_, 0.5f);
  const float width = std::clamp(
      pulse_width_.Next(patch.pulse_width, smoothing_) + moved(&Depths::pulse_width), 0.5f, 0.95f);
  const float sub_level = std::clamp(
      sub_level_.Next(patch.sub_level, smoothing_) + moved(&Depths::sub_level), 0.0f, 1.0f);
  const float noise_level = std::clamp(
      noise_level_.Next(patch.noise_level, smoothing_) + moved(&Depths::noise_level), 0.0f, 1.0f);
  // Changing how fast its phase moves, and not the phase, keeps a new octave
  // from clicking.
  const float sub = sub_.Next(patch.sub_wave, std::ldexp(increment, -patch.sub_octave), 0.5f);
  const float main = oscillator_.Next(patch.wave, increment, width, patch.unison,
                                      detune_.Next(patch.detune_cents, smoothing_), smoothing_);
  const float raw = main + sub_level * sub + noise_level * noise_gain_ * noise_.Signed();

  constexpr float kMiddleC = 60.0f;  // Where key tracking leaves the cutoff alone.
  const float tracked = key_track_.Next(patch.key_track, smoothing_) * (note - kMiddleC) / 12.0f;
  const float cutoff = std::exp2(cutoff_log2_.Next(cutoff_log2, smoothing_) + tracked +
                                 moved(&Depths::cutoff_octaves));
  // Filter holds both to its own range.
  const float filtered = filter_.Process(
      raw,
      {.type = patch.filter_type,
       .slope = patch.filter_slope,
       .cutoff_hz = std::min(cutoff, 20000.0f),
       .resonance = resonance_.Next(patch.resonance, smoothing_) + moved(&Depths::resonance)},
      sample_rate_, smoothing_);
  const float loudness = std::min(
      gain_.Next(gain, smoothing_) * std::pow(10.0f, moved(&Depths::level_db) / 20.0f), 1.0f);
  // This also bounds the resonant peak, which can reach 20 dB.
  const float out = drive_.Next(filtered, drive_gain_.Next(drive_gain, smoothing_), sample_rate_) *
                    envelope * loudness;
  return last_ = std::clamp(out + Fade(), -1.0f, 1.0f);
}

float Voice::Fade() {
  const float left = std::max(1.0f - since_cut_ / (0.002f * sample_rate_), 0.0f);
  since_cut_ += 1.0f;
  return cut_ * left;
}

}  // namespace moono
