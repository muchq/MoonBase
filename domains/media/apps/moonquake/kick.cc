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

// How far the body swings before the drive.
float Swing(const Patch& patch, const Hit& hit, float seconds) {
  const float strength = Strength(patch, hit);
  return seconds <= patch.hold_s
             ? strength
             : strength * Fall((seconds - patch.hold_s) / patch.decay_s, patch.decay_curve);
}

float Driven(const Patch& patch, float in) { return std::tanh(Gain(patch.drive_db) * in); }

}  // namespace

float Gain(float db) { return db <= kSilentDb ? 0.0f : std::pow(10.0f, db / 20.0f); }

float Hertz(const Patch& patch, const Hit& hit, float seconds) {
  const float keys = patch.key_track ? static_cast<float>(hit.note - kRoot) : 0.0f;
  const float drop = patch.drop_semitones * Fall(seconds / patch.drop_s, patch.drop_curve);
  return patch.tune_hz * std::exp2((keys + drop) / 12.0f);
}

float Loudness(const Patch& patch, const Hit& hit, float seconds) {
  return Driven(patch, Swing(patch, hit, seconds));
}

float Length(const Patch& patch) {
  return std::max(patch.hold_s + patch.decay_s, patch.click > 0.0f ? patch.click_s : 0.0f);
}

void Kick::Prepare(float sample_rate) {
  sample_rate_ = sample_rate;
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
    const float body = std::sin(kTwoPi * static_cast<float>(phase_)) * Swing(patch_, hit_, at);
    hit = Driven(patch_, body + Click(at));
    phase_ += static_cast<double>(std::min(bend_ * Hertz(patch_, hit_, at) / sample_rate_, 0.45f));
    phase_ -= std::floor(phase_);
    ++age_;
    sounding_ = seconds() < Length(patch_);
  }
  // Only into the room the new hit leaves, so the two never clip.
  last_ = hit + tail_ * (1.0f - std::abs(hit));
  tail_ *= 1.0f - audio::Approach(0.008f, 0.01f, sample_rate_);
  if (std::abs(tail_) < 1e-5f) tail_ = 0.0f;
  return last_ * level_.Next(Gain(level_db), audio::Approach(0.02f, 0.01f, sample_rate_));
}

}  // namespace moonquake
