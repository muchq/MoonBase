#include "domains/media/libs/audio/dsp/limiter.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace audio {
namespace {

constexpr float kAhead = 0.002f;     // Seconds it has to turn down in.
constexpr float kLoudest = 1e6f;     // 120 dB over full scale. No sound is.
constexpr float kSmoothing = 0.02f;  // Seconds for a knob to take hold.

// How much lower to keep the wave between samples, since kSteps places on it can
// miss its very top.
constexpr float kMissed = 1.01f;

// Automatic release, in seconds. A hit is over long before it counts as held.
constexpr float kFast = 0.09f;
constexpr float kHeld = 0.7f;
constexpr float kSlow = 2.0f;
constexpr float kHalfCycle = 0.025f;  // Of the lowest note. Its peaks are this far apart.

float Gain(float db) { return std::pow(10.0f, db / 20.0f); }

// Also gets rid of what isn't a number.
float Sane(float in) { return std::abs(in) <= kLoudest ? in : 0.0f; }

}  // namespace

PeakFinder::PeakFinder() {
  for (size_t tap = 0; tap < kTaps; ++tap)
    for (size_t step = 0; step < kSteps; ++step) {
      const double x = static_cast<double>(tap) - (kReach - 1) - static_cast<double>(step) / kSteps;
      const double turn = std::numbers::pi * x;
      const double window = std::cos(turn / (kTaps + 1));
      if (step == 0) {
        kernel_[tap][step] = tap == kReach - 1 ? 1.0f : 0.0f;
      } else {
        kernel_[tap][step] = static_cast<float>(kMissed * std::sin(turn) / turn * window);
      }
    }
}

float PeakFinder::Next(std::array<float, 2> in) {
  float peak = 0.0f;
  for (size_t side = 0; side < in.size(); ++side) {
    auto& recent = recent_[side];
    recent[next_] = recent[next_ + kTaps] = in[side];
    std::array<float, kSteps> wave{};
    for (size_t tap = 0; tap < kTaps; ++tap)
      for (size_t step = 0; step < kSteps; ++step)
        wave[step] += kernel_[tap][step] * recent[next_ + 1 + tap];
    for (float at : wave) peak = std::max(peak, std::abs(at));
  }
  next_ = (next_ + 1) % kTaps;
  return peak;
}

void Highest::Prepare(size_t count) {
  falling_.assign(count, {});
  Reset();
}

void Highest::Reset() { first_ = size_ = 0; }

float Highest::Next(float value) {
  const size_t count = falling_.size();
  if (size_ > 0 && falling_[first_].at + count <= now_) {
    first_ = (first_ + 1) % count;
    --size_;
  }
  while (size_ > 0 && falling_[(first_ + size_ - 1) % count].value <= value) --size_;
  falling_[(first_ + size_++) % count] = {value, now_++};
  return falling_[first_].value;
}

void Average::Prepare(size_t count) {
  recent_.resize(count);
  Reset();
}

void Average::Reset() {
  std::ranges::fill(recent_, kOne);
  sum_ = kOne * static_cast<std::int64_t>(recent_.size());
}

std::int64_t Average::Next(std::int64_t gain) {
  sum_ += gain - recent_[next_];
  recent_[next_] = gain;
  next_ = (next_ + 1) % recent_.size();
  return sum_ / static_cast<std::int64_t>(recent_.size());
}

void Limiter::Prepare(float sample_rate) {
  sample_rate_ = sample_rate;
  smoothing_ = Approach(kSmoothing, 0.01f, sample_rate);
  fast_ = Approach(kFast, 0.1f, sample_rate);
  hold_ = Approach(kHeld, 0.1f, sample_rate);
  slow_ = Approach(kSlow, 0.1f, sample_rate);
  // Two short averages in a row bend the gain more gently than a long one.
  const auto half = static_cast<size_t>(std::ceil(kAhead * sample_rate / 2.0f)) + 1;
  for (auto& average : averages_) average.Prepare(half);
  // Both averages have to see nothing but gains that suit the sample coming out, and
  // the wave on either side of it.
  highest_.Prepare(2 * half);
  lately_.Prepare(static_cast<size_t>(std::ceil(kHalfCycle * sample_rate)));
  delay_.resize(PeakFinder::kReach + 2 * half - 2);
  Reset();
}

void Limiter::Reset() {
  fresh_ = true;
  peaks_.Reset();
  highest_.Reset();
  lately_.Reset();
  reduction_ = held_ = 0.0f;
  for (auto& average : averages_) average.Reset();
  gain_ = 1.0f;
  std::ranges::fill(delay_, Frame{});
}

void Limiter::Follow(const LimiterSettings& settings) {
  drive_target_ = Gain(-settings.threshold_db);
  ceiling_target_ = Gain(settings.ceiling_db);
  automatic_ = settings.automatic;
  release_ = Approach(settings.release_s, 0.1f, sample_rate_);
}

// Works in units of the ceiling, until the end.
Limiter::Frame Limiter::Next(Frame in) {
  if (fresh_) {
    drive_.Snap(drive_target_);
    ceiling_.Snap(ceiling_target_);
    fresh_ = false;
  }
  const float drive = drive_.Next(drive_target_, smoothing_);
  const float ceiling = ceiling_.Next(ceiling_target_, smoothing_);
  for (float& side : in) side = Sane(side) * drive;

  const float peak = peaks_.Next(in);
  const float reduction = Release(highest_.Next(peak > 1.0f ? std::log(peak) : 0.0f));
  auto gain = static_cast<std::int64_t>(std::exp(-static_cast<double>(reduction)) *
                                        static_cast<double>(Average::kOne));
  for (auto& average : averages_) gain = average.Next(gain);
  gain_ = static_cast<float>(static_cast<double>(gain) / static_cast<double>(Average::kOne));

  std::swap(in, delay_[next_]);
  next_ = (next_ + 1) % delay_.size();
  // The gain is right but for rounding.
  for (float& side : in) side = std::clamp(side * gain_, -1.0f, 1.0f) * ceiling;
  return in;
}

float Limiter::Release(float needed) {
  const float lately = lately_.Next(needed);
  held_ += (lately > held_ ? hold_ : slow_) * (lately - held_);
  const float rest = automatic_ ? held_ : 0.0f;
  reduction_ += (automatic_ ? fast_ : release_) * (rest - reduction_);
  return reduction_ = std::max(reduction_, needed);
}

float Limiter::reduction_db() const { return gain_ >= 1.0f ? 0.0f : -20.0f * std::log10(gain_); }

}  // namespace audio
