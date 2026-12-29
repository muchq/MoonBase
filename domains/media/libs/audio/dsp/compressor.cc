#include "domains/media/libs/audio/dsp/compressor.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace audio {
namespace {

constexpr float kLargest = 1e4f;  // Of what comes in. 80 dB over is a fault, not a sound.
constexpr float kSmallest = 1e-6f;
constexpr float kFlat = std::numbers::sqrt2_v<float>;  // Damping that leaves no peak.

float Clean(float in) { return std::isfinite(in) ? std::clamp(in, -kLargest, kLargest) : 0.0f; }

float Gain(float db) { return std::pow(10.0f, db / 20.0f); }

// How much less comes out for each dB more in.
float Slope(float ratio) { return 1.0f - 1.0f / ratio; }

float Reduction(float over_db, float slope, float knee_db) {
  if (2.0f * std::abs(over_db) >= knee_db) return slope * std::max(over_db, 0.0f);
  const float into = over_db + knee_db / 2.0f;
  return slope * into * into / (2.0f * knee_db);
}

}  // namespace

float Compressor::ReductionAt(float level_db, const CompressorSettings& settings) {
  return Reduction(level_db - settings.threshold_db, Slope(settings.ratio), settings.knee_db);
}

void Compressor::Prepare(float sample_rate) {
  sample_rate_ = sample_rate;
  smoothing_ = Approach(0.02f, 0.01f, sample_rate);
  amplitude_.Prepare(sample_rate);
  Reset();
}

void Compressor::Reset() {
  low_cut_ = {};
  amplitude_.Reset();
  reduction_db_ = 0.0;
  fresh_ = true;
}

CompressorLevels Compressor::Process(const CompressorSettings& settings, float* left, float* right,
                                     const float* side_left, const float* side_right, int samples) {
  const float slope = Slope(settings.ratio), makeup = Gain(settings.makeup_db);
  const float mix = settings.bypassed ? 0.0f : settings.mix;
  const float external = settings.external && side_left != nullptr ? 1.0f : 0.0f;
  const bool cuts = settings.low_cut_hz > 0.0f;
  // While it fades out, it stays where it was.
  const float cut_hz = cuts ? settings.low_cut_hz : cut_hz_.value();
  if (fresh_) {
    threshold_.Snap(settings.threshold_db);
    slope_.Snap(slope);
    knee_.Snap(settings.knee_db);
    makeup_.Snap(makeup);
    mix_.Snap(mix);
    external_.Snap(external);
    cut_.Snap(cuts ? 1.0f : 0.0f);
    cut_hz_.Snap(settings.low_cut_hz);
    fresh_ = false;
  }
  const double attack = Approach(settings.attack_s, 1.0f / std::numbers::e_v<float>, sample_rate_);
  const double release =
      Approach(settings.release_s, 1.0f / std::numbers::e_v<float>, sample_rate_);

  CompressorLevels levels;
  double most_db = 0.0;
  for (int n = 0; n < samples; ++n) {
    const float in[2] = {Clean(left[n]), Clean(right == nullptr ? left[n] : right[n])};
    float key[2] = {in[0], in[1]};
    const float from_side = external_.Next(external, smoothing_);
    if (side_left != nullptr) {
      key[0] += from_side * (Clean(side_left[n]) - key[0]);
      key[1] += from_side * (Clean((side_right == nullptr ? side_left : side_right)[n]) - key[1]);
    }
    const float cut = cut_.Next(cuts ? 1.0f : 0.0f, smoothing_);
    const float pitch = Poles::Pitch(cut_hz_.Next(cut_hz, smoothing_), sample_rate_);
    for (size_t side = 0; side < 2; ++side)
      key[side] += cut * (low_cut_[side].Next(key[side], pitch, kFlat).high - key[side]);

    const float heard = amplitude_.Next(key[0], key[1]);
    const float over_db = 20.0f * std::log10(std::max(heard, kSmallest)) -
                          threshold_.Next(settings.threshold_db, smoothing_);
    const double wanted_db = Reduction(over_db, slope_.Next(slope, smoothing_),
                                       knee_.Next(settings.knee_db, smoothing_));
    reduction_db_ += (wanted_db > reduction_db_ ? attack : release) * (wanted_db - reduction_db_);

    const float made = static_cast<float>(std::exp(-reduction_db_ * std::numbers::ln10 / 20.0)) *
                       makeup_.Next(makeup, smoothing_);
    const float gain = 1.0f + mix_.Next(mix, smoothing_) * (made - 1.0f);
    left[n] = gain * in[0];
    if (right != nullptr) right[n] = gain * in[1];

    levels.heard = std::max(levels.heard, heard);
    levels.out = std::max({levels.out, std::abs(left[n]), right ? std::abs(right[n]) : 0.0f});
    most_db = std::max(most_db, reduction_db_);
  }
  if (!settings.bypassed) levels.reduction_db = static_cast<float>(most_db);
  return levels;
}

}  // namespace audio
