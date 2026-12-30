#include "domains/media/apps/moonquake/kick.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace moonquake {
namespace {

constexpr float kTwoPi = 2.0f * std::numbers::pi_v<float>;

// From 1 to 0 as `along` goes from 0 to 1, and exactly 0 from there on.
float Fall(float along, float curve) {
  if (along >= 1.0f) return 0.0f;
  const float steep = 10.0f * curve;
  if (steep < 0.01f) return 1.0f - along;
  const float end = std::exp(-steep);
  return (std::exp(-steep * along) - end) / (1.0f - end);
}

float Strength(const Patch& patch, const Hit& hit) {
  return 1.0f - patch.velocity * (1.0f - hit.velocity);
}

// What the dip leaves of the body, from the end of the attack.
float Dipped(const Patch& patch, float seconds) {
  if (seconds >= DipLength(patch)) return 1.0f;
  const bool falling = seconds < patch.dip_s;
  const float away =  // From the bottom, where it is level.
      falling ? 1.0f - seconds / patch.dip_s : (seconds - patch.dip_s) / patch.rise_s;
  return std::lerp(patch.dip, falling ? patch.start : 1.0f, away * away);
}

// How far the body swings before the drive.
float Swing(const Patch& patch, const Hit& hit, float seconds) {
  const float strength = Strength(patch, hit);
  const float risen = seconds < patch.attack_s ? seconds / patch.attack_s : 1.0f;
  const float fallen = (seconds - DecayStart(patch)) / patch.decay_s;
  const float left = fallen <= 0.0f ? 1.0f : Fall(fallen, patch.decay_curve);
  return strength * risen * Dipped(patch, std::max(seconds - patch.attack_s, 0.0f)) * left;
}

// How much of its `n`th harmonic a wave has, against the first.
float Partial(Overtones overtones, int n) {
  const auto order = static_cast<float>(n);
  switch (overtones) {
    case Overtones::kTriangle:
      return n % 2 == 0 ? 0.0f : (n % 4 == 1 ? 1.0f : -1.0f) / (order * order);
    case Overtones::kSquare:
      return n % 2 == 0 ? 0.0f : 1.0f / order;
    case Overtones::kSaw:
      return 1.0f / order;
  }
  return 0.0f;
}

// The body `phase` of the way through a cycle, moving on by `increment` each sample.
float Wave(const Patch& patch, float phase, float increment) {
  constexpr int kPartials = 8;
  float sum = std::sin(kTwoPi * phase);
  if (patch.harmonics == 0.0f) return sum;
  for (int n = 2; n <= kPartials; ++n) {
    // Out by the top of what the sample rate can hold.
    const float room = std::min((0.45f - static_cast<float>(n) * increment) / 0.05f, 1.0f);
    if (room <= 0.0f) break;
    if (const float share = Partial(patch.overtones, n); share != 0.0f)
      sum += room * patch.harmonics * share * std::sin(kTwoPi * static_cast<float>(n) * phase);
  }
  return sum;
}

}  // namespace

float Gain(float db) { return db <= kSilentDb ? 0.0f : std::pow(10.0f, db / 20.0f); }

float Hertz(const Patch& patch, const Hit& hit, float seconds) {
  const float keys = patch.key_track ? static_cast<float>(hit.note - kRoot) : 0.0f;
  const float drop = patch.drop_semitones * Fall(seconds / patch.drop_s, patch.drop_curve);
  const float end = BodyLength(patch);
  const float along = seconds <= patch.drop_s || end <= patch.drop_s
                          ? 0.0f
                          : std::min((seconds - patch.drop_s) / (end - patch.drop_s), 1.0f);
  return patch.tune_hz * std::exp2((keys + drop + along * patch.tail_semitones) / 12.0f);
}

float Driven(const Patch& patch, float in) {
  const float pushed = Gain(patch.drive_db) * in;
  switch (patch.drive_type) {
    case DriveType::kSoft:
      return std::tanh(pushed);
    case DriveType::kHard:
      return std::clamp(pushed, -1.0f, 1.0f);
    case DriveType::kFold:  // Past the top it comes back down.
      return std::asin(std::sin(kTwoPi / 4.0f * pushed)) / (kTwoPi / 4.0f);
  }
  return 0.0f;
}

float Loudness(const Patch& patch, const Hit& hit, float seconds) {
  const float swing = Swing(patch, hit, seconds);
  // On its way there it has been to the top of the fold.
  if (patch.drive_type == DriveType::kFold && Gain(patch.drive_db) * swing >= 1.0f) return 1.0f;
  return Driven(patch, swing);
}

float DipLength(const Patch& patch) {
  return patch.dip_s > 0.0f ? patch.dip_s + patch.rise_s : 0.0f;
}

float DecayStart(const Patch& patch) { return patch.attack_s + DipLength(patch) + patch.hold_s; }

float BodyLength(const Patch& patch) { return DecayStart(patch) + patch.decay_s; }

float Length(const Patch& patch) {
  return std::max(BodyLength(patch), patch.click > 0.0f ? patch.click_s : 0.0f);
}

void Kick::Prepare(float sample_rate) {
  sample_rate_ = sample_rate;
  fade_ = audio::Approach(0.008f, 0.01f, sample_rate);
  glide_ = audio::Approach(0.02f, 0.01f, sample_rate);
  Silence();
}

void Kick::Silence() {
  sounding_ = false;
  last_ = tail_ = 0.0f;
}

void Kick::Strike(const Patch& patch, const Hit& hit) {
  if (idle()) {
    level_.Snap(Gain(patch.level_db));
    last_ = 0.0f;
  }
  tail_ = last_;
  patch_ = patch;
  hit_ = hit;
  sounding_ = true;
  age_ = 0;
  phase_ = 0.0;
  // Overtones change how high the wave goes, and Loudness counts on it being 1.
  constexpr int kSteps = 128;
  float peak = 0.0f;
  for (int i = 0; i < kSteps; ++i)
    peak = std::max(peak, std::abs(Wave(patch, static_cast<float>(i) / kSteps, 0.0f)));
  even_ = 1.0f / peak;
  noise_ = 1;
  filter_.Reset();
}

void Kick::Bend(float semitones) { bend_ = std::exp2(semitones / 12.0f); }

float Kick::Click(float seconds) {
  if (patch_.click == 0.0f || seconds >= patch_.click_s) return 0.0f;
  const float level = patch_.click * Strength(patch_, hit_) * Fall(seconds / patch_.click_s, 0.5f);
  if (patch_.click_type == ClickType::kTick)
    return level * std::sin(kTwoPi * patch_.click_hz * seconds);
  noise_ = noise_ * 1664525u + 1013904223u;
  const float white = static_cast<float>(noise_ >> 8) / static_cast<float>(1u << 23) - 1.0f;
  // The filter lets through a share of the noise that grows with its cutoff.
  const float share = 0.6f * std::sqrt(sample_rate_ / patch_.click_hz);
  return level * share *
         filter_.Process(
             white, {audio::FilterType::kBandPass, audio::FilterSlope::k12, patch_.click_hz, 0.3f},
             sample_rate_, 1.0f);
}

float Kick::Next(float level_db) {
  if (idle()) return 0.0f;
  float hit = 0.0f;
  if (sounding_) {
    const float at = seconds();
    const float increment = std::min(bend_ * Hertz(patch_, hit_, at) / sample_rate_, 0.45f);
    const float body =
        even_ * Wave(patch_, static_cast<float>(phase_), increment) * Swing(patch_, hit_, at);
    hit = Driven(patch_, body + Click(at));
    phase_ += static_cast<double>(increment);
    phase_ -= std::floor(phase_);
    ++age_;
    sounding_ = seconds() < Length(patch_);
  }
  // Only into the room the new hit leaves, so the two never clip.
  last_ = hit + tail_ * (1.0f - std::abs(hit));
  tail_ *= 1.0f - fade_;
  if (std::abs(tail_) < 1e-5f) tail_ = 0.0f;
  return last_ * level_.Next(Gain(level_db), glide_);
}

}  // namespace moonquake
