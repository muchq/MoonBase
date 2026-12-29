#include "domains/media/libs/audio/dsp/delay.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <numbers>

#include "domains/media/libs/audio/dsp/level.h"

namespace audio {
namespace {

constexpr float kFlat = std::numbers::sqrt2_v<float>;  // Damping that leaves no peak.
constexpr float kQuiet = 1e-5f;                        // Below hearing.
constexpr double kTailDb = 80.0;
constexpr float kSmoothing = 0.02f;  // Seconds to within 1%.
// How far a slide moves in each sample. The most is an octave either way, and the least
// makes it arrive.
constexpr double kMostLonger = 0.5, kMostShorter = 1.0, kLeast = 0.001;

// Leaves a sound alone up to full scale, and never gives more than twice that.
float Contain(float in) {
  const float size = std::abs(in);
  return size <= 1.0f ? in : std::copysign(2.0f - 1.0f / size, in);
}

// A cubic through `from` and `to`, and the samples either side of them.
float Between(float before, float from, float to, float after, float along) {
  const float a = 0.5f * (after - before) + 1.5f * (from - to);
  const float b = before - 2.5f * from + 2.0f * to - 0.5f * after;
  const float c = 0.5f * (to - before);
  return ((a * along + b) * along + c) * along + from;
}

}  // namespace

float Delay::SecondsOf(const NoteLength& note, const Song& song) {
  double seconds = note.In(song) * 60.0 / song.bpm;
  while (seconds > kLongest) seconds /= 2.0;
  return static_cast<float>(seconds);
}

double Delay::Tail(const DelaySettings& settings) {
  constexpr double kForever = std::numeric_limits<double>::infinity();
  if (settings.feedback >= 1.0f) return kForever;
  const double drop_db = -20.0 * std::log10(std::max(settings.feedback, 1e-5f));
  const double repeats = 1.0 + std::floor(kTailDb / drop_db);
  // A cut falls by e in this long. The high one also holds each repeat up by as much.
  const auto falls = [](float hz) {
    return hz > 0.0f ? std::numbers::sqrt2 / (2.0 * std::numbers::pi * hz) : 0.0;
  };
  const double low = falls(settings.low_cut_hz), high = falls(settings.high_cut_hz);
  const double rings = kTailDb / 20.0 * std::numbers::ln10 * (low + high);
  // Near the top of what the sample rate can hold, a cut rings for longer than its pitch says.
  const double spare = settings.high_cut_hz > 0.0f ? 0.001 : 0.0;
  const double seconds = repeats * (settings.time_s + high) + rings + spare;
  // Hosts count it in samples, which an int can't hold much more of.
  return seconds <= 3600.0 ? seconds : kForever;
}

double Delay::TailAfterAChange(const DelaySettings& settings, float behind_s) {
  DelaySettings longest = settings;
  longest.time_s = std::max(settings.time_s, behind_s);
  // Two of the steps that smoothing takes to 1% are 80 dB.
  return Tail(longest) + 2.0 * kSmoothing;
}

void Delay::Prepare(float sample_rate) {
  sample_rate_ = sample_rate;
  smoothing_ = Approach(kSmoothing, 0.01f, sample_rate);
  easing_ = Approach(0.06f, 1.0f / std::numbers::e_v<float>, sample_rate);
  // With room for the cubic.
  const auto longest = static_cast<size_t>(std::ceil(kLongest * sample_rate)) + 4;
  for (auto& side : line_) side.assign(std::bit_ceil(longest), 0.0f);
  Reset();
}

void Delay::Reset() {
  low_cut_ = high_cut_ = {};
  next_ = 0;
  filled_ = 0;
  quiet_ = static_cast<int>(line_[0].size());
  fresh_ = true;
}

float Delay::Before(size_t side, int samples) const {
  if (samples > filled_) return 0.0f;
  const auto& line = line_[side];
  return line[(next_ - static_cast<size_t>(samples)) & (line.size() - 1)];
}

float Delay::Tap(size_t side) const {
  const int whole = static_cast<int>(delay_);
  const auto along = static_cast<float>(delay_ - whole);
  if (along == 0.0f) return Before(side, whole);
  return Between(Before(side, whole - 1), Before(side, whole), Before(side, whole + 1),
                 Before(side, whole + 2), along);
}

void Delay::Slide(double to) {
  const double away = to - delay_;
  // With nothing to hear on the way, there is no need to go by it.
  if (std::abs(away) <= kLeast || quiet_ > std::max(delay_, to) + 2.0) {
    delay_ = to;
    return;
  }
  delay_ += away > 0.0 ? std::clamp(easing_ * away, kLeast, kMostLonger)
                       : -std::clamp(-easing_ * away, kLeast, kMostShorter);
}

void Delay::Process(const DelaySettings& settings, float* left, float* right, int samples) {
  const double delay = std::round(static_cast<double>(sample_rate_) *
                                  std::clamp(settings.time_s, kShortest, kLongest));
  const bool cuts_low = settings.low_cut_hz > 0.0f, cuts_high = settings.high_cut_hz > 0.0f;
  const float crossed = settings.ping_pong && right != nullptr ? 1.0f : 0.0f;
  const float mix = settings.bypassed ? 0.0f : settings.mix;
  // While one fades out, it stays where it was.
  const float low_pitch =
      cuts_low || fresh_ ? Poles::Pitch(settings.low_cut_hz, sample_rate_) : low_pitch_.value();
  const float high_pitch =
      cuts_high || fresh_ ? Poles::Pitch(settings.high_cut_hz, sample_rate_) : high_pitch_.value();
  if (fresh_) {
    delay_ = delay;
    low_pitch_.Snap(low_pitch);
    high_pitch_.Snap(high_pitch);
    cuts_low_.Snap(cuts_low ? 1.0f : 0.0f);
    cuts_high_.Snap(cuts_high ? 1.0f : 0.0f);
    feedback_.Snap(settings.feedback);
    crossed_.Snap(crossed);
    mix_.Snap(mix);
    fresh_ = false;
  }

  // Smoothing stalls just short, which adds up over enough repeats.
  if (std::abs(settings.feedback - feedback_.value()) < 1e-4f) feedback_.Snap(settings.feedback);

  const int length = static_cast<int>(line_[0].size());
  for (int n = 0; n < samples; ++n) {
    if (delay_ != delay) Slide(delay);
    const float low = low_pitch_.Next(low_pitch, smoothing_);
    const float high = high_pitch_.Next(high_pitch, smoothing_);
    const float cut_low = cuts_low_.Next(cuts_low ? 1.0f : 0.0f, smoothing_);
    const float cut_high = cuts_high_.Next(cuts_high ? 1.0f : 0.0f, smoothing_);
    Sides out;
    for (size_t side = 0; side < 2; ++side) {
      float& heard = out[side] = Tap(side);
      heard += cut_low * (low_cut_[side].Next(heard, low, kFlat).high - heard);
      heard += cut_high * (high_cut_[side].Next(heard, high, kFlat).low - heard);
    }

    const Sides in{Clean(left[n]), Clean(right == nullptr ? left[n] : right[n])};
    const float cross = crossed_.Next(crossed, smoothing_);
    const float feedback = feedback_.Next(settings.feedback, smoothing_);
    // Crossed, it all goes in on the left, and each side feeds the other.
    const Sides enters{in[0] + cross * ((in[0] + in[1]) / 2.0f - in[0]), in[1] - cross * in[1]};
    float loudest = 0.0f;
    for (size_t side = 0; side < 2; ++side) {
      const float back = out[side] + cross * (out[1 - side] - out[side]);
      const float goes = Contain(enters[side] + feedback * back);
      line_[side][next_] = goes;
      loudest = std::max(loudest, std::abs(goes));
    }
    next_ = (next_ + 1) & (line_[0].size() - 1);
    filled_ = std::min(filled_ + 1, length);
    quiet_ = loudest > kQuiet ? 0 : std::min(quiet_ + 1, length);

    const float wet = mix_.Next(mix, smoothing_);
    left[n] = (1.0f - wet) * in[0] + wet * out[0];
    if (right != nullptr) right[n] = (1.0f - wet) * in[1] + wet * out[1];
  }
}

}  // namespace audio
