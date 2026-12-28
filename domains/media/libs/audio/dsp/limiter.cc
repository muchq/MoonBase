#include "domains/media/libs/audio/dsp/limiter.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace audio {
namespace {

// It aims this far under the ceiling. The wave between samples can only be
// worked out so closely, and the last bit of a float rounds either way.
constexpr float kRoomDb = 0.1f;
constexpr float kLargest = 1e4f;  // Of what comes in. 80 dB over is a fault, not a sound.

constexpr float kLookAhead = 0.0015f;  // Seconds.

// Automatic release: a passing peak is let go quickly, and what lasts, slowly.
constexpr float kPassing = 0.02f;
constexpr float kLasting = 2.0f;
constexpr float kNoticing = 0.3f;  // How long that takes to count as lasting.
constexpr float kWaiting = 0.05f;  // For the next peak. A 20 Hz tone has one every 25 ms.

// To see between samples: how many are weighed up, and into how many steps.
constexpr size_t kTaps = 48;
constexpr size_t kSteps = 8;

// Near half the sample rate, the wave also hangs on samples out of that reach. How
// far it goes there is a guess from how loud what is up there has been: this many
// times over is added to the peak. Music has next to nothing there, and a click is
// over too soon to count.
constexpr double kTop = 0.03;  // As a part of the range, from the top down.
constexpr float kTopRoom = 3.0f;
constexpr float kLately = 48.0f;    // Samples.
constexpr float kMostRoom = 0.25f;  // Of the peak, so what is 2 dB under is never touched.

// The first step is the sample itself.
using Weights = std::array<std::array<float, kSteps>, kTaps>;

const Weights& SincWeights() {
  static const Weights kWeights = [] {
    Weights weights;
    for (size_t step = 0; step < kSteps; ++step) {
      double sum = 0.0;
      std::array<double, kTaps> taps;
      for (size_t i = 0; i < kTaps; ++i) {
        const double at = std::numbers::pi * (static_cast<double>(i) - (kTaps / 2.0 - 1.0) -
                                              static_cast<double>(step) / kSteps);
        const double window = 0.54 + 0.46 * std::cos(at / (kTaps / 2.0));
        taps[i] = window * (at == 0.0 ? 1.0 : std::sin(at) / at);
        sum += taps[i];
      }
      for (size_t i = 0; i < kTaps; ++i) weights[i][step] = static_cast<float>(taps[i] / sum);
    }
    return weights;
  }();
  return kWeights;
}

float Gain(float db) { return std::pow(10.0f, db / 20.0f); }

// What is left of anything after one sample of falling for this long.
double Fall(double seconds, double sample_rate) { return std::exp(-1.0 / (seconds * sample_rate)); }

}  // namespace

double Limiter::Mean::Next(double value) {
  sum += value - window[at];
  window[at] = value;
  at = (at + 1) % window.size();
  return sum / static_cast<double>(window.size());
}

void Limiter::Mean::Fill(double value) {
  std::ranges::fill(window, value);
  at = 0;
  sum = value * static_cast<double>(window.size());
}

float Limiter::Top::Next(float in) {
  static const float kPitch = static_cast<float>(std::tan(std::numbers::pi / 2.0 * kTop));
  // With every other sample upside down, the top of the range is the bottom.
  flip = -flip;
  const float low = poles[1].Next(poles[0].Next(flip * in, kPitch, 1.848f).low, kPitch, 0.765f).low;
  square += (low * low - square) / kLately;
  return std::sqrt(2.0f * square);
}

void Limiter::Prepare(float sample_rate) {
  sample_rate_ = sample_rate;
  const size_t ahead = std::max<size_t>(2, std::lround(kLookAhead * sample_rate));
  latency_ = static_cast<int>(kTaps / 2 + ahead - 1);
  size_ = std::max(kTaps, static_cast<size_t>(latency_) + 1);
  for (Side& side : sides_) {
    side.dry.resize(size_);
    side.driven.resize(2 * size_);
  }
  demands_.resize(ahead);
  // One after the other, they reach over exactly the look-ahead.
  means_[0].window.resize((ahead + 1) / 2);
  means_[1].window.resize(ahead + 1 - (ahead + 1) / 2);
  smoothing_ = Approach(0.02f, 0.01f, sample_rate);
  passing_fall_ = Fall(kPassing, sample_rate);
  lasting_fall_ = Fall(kLasting, sample_rate);
  noticing_ = 1.0 - Fall(kNoticing, sample_rate);
  SincWeights();
  Reset();
}

void Limiter::Reset() {
  for (Side& side : sides_) {
    std::ranges::fill(side.dry, 0.0f);
    std::ranges::fill(side.driven, 0.0f);
    side.top = {};
  }
  for (Mean& mean : means_) mean.Fill(1.0);
  now_ = first_ = count_ = 0;
  clock_ = 0;
  reduction_db_ = lasting_db_ = 0.0;
  waited_ = 0.0f;
  fresh_ = true;
}

float Limiter::Peak() {
  const Weights& weights = SincWeights();
  float peak = 0.0f;
  for (size_t s = 0; s < sides_used_; ++s) {
    const float* const last = sides_[s].driven.data() + now_ + size_ + 1 - kTaps;
    std::array<float, kSteps> wave{};
    for (size_t i = 0; i < kTaps; ++i)
      for (size_t step = 0; step < kSteps; ++step) wave[step] += weights[i][step] * last[i];
    float highest = 0.0f;
    for (float w : wave) highest = std::max(highest, std::abs(w));
    const float room = kTopRoom * sides_[s].top.Next(sides_[s].driven[now_]);
    peak = std::max(peak, highest + std::min(room, kMostRoom * highest));
  }
  return peak;
}

float Limiter::Hold(float demand_db) {
  const auto place = [&](size_t i) -> Demand& { return demands_[(first_ + i) % demands_.size()]; };
  if (count_ > 0 && place(0).at + demands_.size() <= clock_) {
    first_ = (first_ + 1) % demands_.size();
    --count_;
  }
  while (count_ > 0 && place(count_ - 1).db <= demand_db) --count_;
  place(count_++) = {demand_db, clock_++};
  return place(0).db;
}

double Limiter::Follow(double held_db, const LimiterSettings& settings) {
  if (!settings.automatic) {
    lasting_db_ = 0.0;
  } else if (held_db >= lasting_db_) {
    waited_ = 0.0f;
  } else if ((waited_ += 1.0f / sample_rate_) > kWaiting) {
    lasting_db_ *= lasting_fall_;
  }
  const double rest = std::max(held_db, lasting_db_);
  reduction_db_ =
      held_db >= reduction_db_
          ? held_db
          : rest + (reduction_db_ - rest) * (settings.automatic ? passing_fall_ : fall_);
  if (settings.automatic) lasting_db_ += std::max(0.0, reduction_db_ - lasting_db_) * noticing_;
  if (reduction_db_ < 1e-4) reduction_db_ = lasting_db_ = 0.0;
  return reduction_db_;
}

LimiterLevels Limiter::Process(const LimiterSettings& settings, float* left, float* right,
                               int samples) {
  float* const sounds[] = {left, right};
  sides_used_ = right == nullptr ? 1 : 2;
  const float drive = Gain(-settings.threshold_db), ceiling = Gain(settings.ceiling_db);
  const float wet = settings.bypassed ? 0.0f : 1.0f;
  if (fresh_) {
    drive_.Snap(drive);
    ceiling_.Snap(ceiling);
    wet_.Snap(wet);
    fresh_ = false;
  }
  fall_ = Fall(settings.release_s, sample_rate_);

  LimiterLevels levels;
  float lowest = 1.0f;
  const auto late = static_cast<size_t>(latency_);
  for (int n = 0; n < samples; ++n) {
    now_ = now_ + 1 == size_ ? 0 : now_ + 1;
    const float raise = drive_.Next(drive, smoothing_);
    for (size_t s = 0; s < sides_used_; ++s) {
      const float in = sounds[s][n];
      Side& side = sides_[s];
      side.dry[now_] = std::isfinite(in) ? std::clamp(in, -kLargest, kLargest) : 0.0f;
      side.driven[now_] = side.driven[now_ + size_] = raise * side.dry[now_];
    }
    const float peak = Peak();
    const float over_db = peak > 0.9f ? 20.0f * std::log10(peak) + kRoomDb : 0.0f;
    const double down_db = Follow(Hold(std::max(over_db, 0.0f)), settings);
    const double gain = means_[1].Next(
        means_[0].Next(down_db > 0.0 ? std::exp(-down_db * std::numbers::ln10 / 20.0) : 1.0));

    const float top = ceiling_.Next(ceiling, smoothing_);
    const float heard = wet_.Next(wet, smoothing_);
    for (size_t s = 0; s < sides_used_; ++s) {
      const float dry = sides_[s].dry[(now_ + size_ - late) % size_];
      const float limited = sides_[s].driven[now_ + size_ - late] * top * static_cast<float>(gain);
      const float out = dry + heard * (limited - dry);
      sounds[s][n] = out;
      levels.out = std::max(levels.out, std::abs(out));
    }
    lowest = std::min(lowest, static_cast<float>(gain));
  }
  if (!settings.bypassed) levels.reduction_db = -20.0f * std::log10(lowest);
  return levels;
}

}  // namespace audio
