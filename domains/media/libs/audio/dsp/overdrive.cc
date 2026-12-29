#include "domains/media/libs/audio/dsp/overdrive.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "domains/media/libs/audio/dsp/level.h"

namespace audio {
namespace {

constexpr float kLeast = 340000.0f;                    // Samples a second to shape at.
constexpr double kSharp = 7.86;                        // Kaiser's beta, for 80 dB down.
constexpr float kFlat = std::numbers::sqrt2_v<float>;  // Damping that leaves no peak.

// How far a tube leans by itself, and for each part of how high the wave is on average.
constexpr float kLean = 0.3f;
constexpr float kLeanMore = 0.3f;

constexpr float kUsualDb = -12.0f;  // Of a sound that drive leaves as loud.

// Folded by all of the drive, a high note is noise, and more of it than there is room for.
constexpr float kFoldShare = 0.75f;
float Push(OverdriveShape shape, float drive_db) {
  return Gain(shape == OverdriveShape::kFold ? kFoldShare * drive_db : drive_db);
}

float Bias(OverdriveShape shape, float height) {
  return shape == OverdriveShape::kTube ? kLean + kLeanMore * height : 0.0f;
}

// The mean of each shape on the way from `a` to `b`. Taking that in place of its height at
// `b` keeps most of what is out of range from folding back, for half a sample of delay.
float MeanBend(float a, float b) {
  return (a + b) / (std::sqrt(1.0f + a * a) + std::sqrt(1.0f + b * b));
}
float MeanLean(float a, float b, float bias) {
  return MeanBend(a + bias, b + bias) - MeanBend(kLean, kLean);
}
float MeanClip(float a, float b) {
  const auto [low, high] = std::minmax(a, b);
  if (low >= -1.0f && high <= 1.0f) return (low + high) / 2.0f;
  if (low >= 1.0f) return 1.0f;
  if (high <= -1.0f) return -1.0f;
  const float from = std::max(low, -1.0f), to = std::min(high, 1.0f);
  const float area = (to - from) * (to + from) / 2.0f + (high - to) - (from - low);
  return std::clamp(area / (high - low), from, to);
}
float MeanFold(float a, float b) {
  const float half = (b - a) / 2.0f;
  const float part = std::abs(half) < 1e-3f ? 1.0f : std::sin(half) / half;
  return std::sin((a + b) / 2.0f) * part;
}

float Shaped(OverdriveShape shape, float x, float bias) {
  switch (shape) {
    case OverdriveShape::kTape:
      return MeanBend(x, x);
    case OverdriveShape::kTube:
      return MeanLean(x, x, bias);
    case OverdriveShape::kClip:
      return MeanClip(x, x);
    case OverdriveShape::kFold:
      return MeanFold(x, x);
  }
  return x;
}

struct Steady {
  float offset, size;  // The mean of it, and the root mean square of the rest.
};
// What becomes of a sine this high.
Steady SteadyOf(OverdriveShape shape, float height) {
  constexpr int kPlaces = 256;
  const float bias = Bias(shape, height * 2.0f / std::numbers::pi_v<float>);
  double sum = 0.0, squares = 0.0;
  for (int i = 0; i < kPlaces; ++i) {
    const double turn = 2.0 * std::numbers::pi * (i + 0.5) / kPlaces;
    const double out = Shaped(shape, height * static_cast<float>(std::sin(turn)), bias);
    sum += out;
    squares += out * out;
  }
  const double mean = sum / kPlaces;
  return {static_cast<float>(mean), static_cast<float>(std::sqrt(squares / kPlaces - mean * mean))};
}

// How much to turn each shape up to be as loud at any drive.
class Makeup {
 public:
  Makeup() {
    const float usual = Gain(kUsualDb);
    for (size_t s = 0; s < kOverdriveShapes; ++s)
      for (size_t i = 0; i < kSteps; ++i) {
        const auto shape = static_cast<OverdriveShape>(s);
        const float height = usual * Push(shape, static_cast<float>(i) / kPerDb);
        gains_[s][i] = usual / std::numbers::sqrt2_v<float> / SteadyOf(shape, height).size;
      }
  }
  float At(size_t shape, float drive_db) const {
    const float at = std::clamp(drive_db, 0.0f, kMostDriveDb) * kPerDb;
    const size_t i = std::min(static_cast<size_t>(at), kSteps - 2);
    return std::lerp(gains_[shape][i], gains_[shape][i + 1], at - static_cast<float>(i));
  }

 private:
  static constexpr float kPerDb = 4.0f;
  static constexpr size_t kSteps = static_cast<size_t>(kMostDriveDb * kPerDb) + 1;
  std::array<std::array<float, kSteps>, kOverdriveShapes> gains_;
};
const Makeup& Makeups() {
  static const Makeup kMakeup;
  return kMakeup;
}

// The bell of a Kaiser window: 1 in the middle, and 0 from an `at` of 1.
double Window(double at) {
  if (std::abs(at) >= 1.0) return 0.0;
  const auto bessel = [](double x) {
    double sum = 1.0, term = 1.0;
    for (int k = 1; k < 40; ++k) sum += term *= (x / 2.0 / k) * (x / 2.0 / k);
    return sum;
  };
  return bessel(kSharp * std::sqrt(1.0 - at * at)) / bessel(kSharp);
}

}  // namespace

OverdriveCurve::OverdriveCurve(OverdriveShape shape, float drive_db, float peak)
    : shape_(shape),
      gain_(Push(shape, drive_db)),
      bias_(Bias(shape, gain_ * peak * 2.0f / std::numbers::pi_v<float>)),
      makeup_(Makeups().At(static_cast<size_t>(shape), drive_db)),
      offset_(SteadyOf(shape, gain_ * peak).offset) {}

float OverdriveCurve::At(float in) const { return Shaped(shape_, gain_ * in, bias_); }

void Overdrive::Prepare(float sample_rate) {
  sample_rate_ = sample_rate;
  times_ = 1;
  while (times_ < kMost && static_cast<float>(times_) * sample_rate < kLeast) times_ *= 2;

  // Both let through what the sample rate has room for. With the half sample that shaping
  // takes, their delays come to a whole number of samples.
  const auto times = static_cast<double>(times_);
  const double middle = times * kReach / 2.0;
  const auto weight = [&](double at, double centre) {
    const double x = std::numbers::pi * (at - centre) / times;
    return Window((at - centre) / (centre + 1.0)) * (x == 0.0 ? 1.0 : std::sin(x) / x);
  };
  double all = 0.0;
  up_ = down_ = {};
  for (size_t p = 0; p < times_; ++p) {
    double sum = 0.0;
    for (size_t i = 0; i < kReach; ++i) sum += weight(static_cast<double>(i * times_ + p), middle);
    for (size_t i = 0; i < kReach; ++i) {
      up_[i][p] = static_cast<float>(weight(static_cast<double>(i * times_ + p), middle) / sum);
      all += weight(static_cast<double>(i * times_ + p), middle - 1.5);
    }
  }
  for (size_t p = 0; p < times_; ++p)
    for (size_t i = 0; i < kReach; ++i)
      down_[i][times_ - 1 - p] =
          static_cast<float>(weight(static_cast<double>(i * times_ + p), middle - 1.5) / all);

  smoothing_ = Approach(0.02f, 0.01f, sample_rate);
  leaning_ = Approach(0.03f, 1.0f / std::numbers::e_v<float>, sample_rate);
  settling_ = 2.0f * std::numbers::pi_v<float> * 5.0f / sample_rate;  // Below any note.
  Makeups();
  Reset();
}

void Overdrive::Reset() {
  sides_ = {};
  now_ = 0;
  fresh_ = true;
}

float Overdrive::Next(Side& side, const Shares& shares, float fold) const {
  Frame to{};
  const float* const driven = side.driven.data() + now_ + kReach;
  for (size_t i = 0; i < kReach; ++i)
    for (size_t p = 0; p < kMost; ++p) to[p] += up_[i][p] * *(driven - i);
  Frame from;
  from[0] = side.last;
  std::copy(to.begin(), to.end() - 1, from.begin() + 1);
  side.last = to[times_ - 1];

  side.height += leaning_ * (std::abs(*driven) - side.height);
  const float bias = Bias(OverdriveShape::kTube, side.height);
  Frame shaped{};
  const auto add = [&](OverdriveShape shape, const auto& mean) {
    const float share = shares[static_cast<size_t>(shape)];
    if (share == 0.0f) return;
    for (size_t p = 0; p < times_; ++p) shaped[p] += share * mean(from[p], to[p]);
  };
  add(OverdriveShape::kTape, MeanBend);
  add(OverdriveShape::kTube, [&](float a, float b) { return MeanLean(a, b, bias); });
  add(OverdriveShape::kClip, MeanClip);
  add(OverdriveShape::kFold, [&](float a, float b) { return MeanFold(fold * a, fold * b); });
  side.shaped[now_] = side.shaped[now_ + kReach] = shaped;

  Frame sums{};
  const Frame* const last = side.shaped.data() + now_ + kReach;
  for (size_t i = 0; i < kReach; ++i)
    for (size_t p = 0; p < kMost; ++p) sums[p] += down_[i][p] * (*(last - i))[p];
  float out = 0.0f;
  for (float sum : sums) out += sum;
  side.offset += settling_ * (out - side.offset);
  return out - side.offset;
}

float Overdrive::Process(const OverdriveSettings& settings, float* left, float* right,
                         int samples) {
  float* const sounds[] = {left, right};
  const size_t sides = right == nullptr ? 1 : 2;
  const float output = Gain(settings.output_db);
  const bool toned = settings.tone_hz > 0.0f;
  const auto share = [&](size_t shape) {
    return shape == static_cast<size_t>(settings.shape) ? 1.0f : 0.0f;
  };
  if (fresh_) {
    for (size_t s = 0; s < kOverdriveShapes; ++s) shares_[s].Snap(share(s));
    drive_db_.Snap(settings.drive_db);
    tone_hz_.Snap(settings.tone_hz);
    toned_.Snap(toned ? 1.0f : 0.0f);
    output_.Snap(output);
    mix_.Snap(settings.mix);
    on_.Snap(settings.bypassed ? 0.0f : 1.0f);
    fresh_ = false;
  }
  // It fades in where it is going, and out where it was.
  if (toned && toned_.value() < 1e-3f) tone_hz_.Snap(settings.tone_hz);
  const float tone_hz = toned ? settings.tone_hz : tone_hz_.value();

  float peak = 0.0f;
  for (int n = 0; n < samples; ++n) {
    now_ = now_ + 1 == kReach ? 0 : now_ + 1;
    const float drive_db = drive_db_.Next(settings.drive_db, smoothing_);
    const float gain = Gain(drive_db), fold = Push(OverdriveShape::kFold, drive_db) / gain;
    Shares shares;
    for (size_t s = 0; s < kOverdriveShapes; ++s) {
      if (shares_[s].Next(share(s), smoothing_) < 1e-5f) shares_[s].Snap(0.0f);
      shares[s] =
          shares_[s].value() == 0.0f ? 0.0f : shares_[s].value() * Makeups().At(s, drive_db);
    }
    const float pitch = Poles::Pitch(tone_hz_.Next(tone_hz, smoothing_), sample_rate_);
    const float tone = toned_.Next(toned ? 1.0f : 0.0f, smoothing_);
    const float mix = mix_.Next(settings.mix, smoothing_);
    const float level = output_.Next(output, smoothing_);
    const float on = on_.Next(settings.bypassed ? 0.0f : 1.0f, smoothing_);
    for (size_t s = 0; s < sides; ++s) {
      Side& side = sides_[s];
      const float in = Clean(sounds[s][n]);
      // The oldest is the one that comes next.
      const float dry = side.dry[(now_ + 1) % kReach];
      side.dry[now_] = in;
      side.driven[now_] = side.driven[now_ + kReach] = gain * in;
      float wet = Next(side, shares, fold);
      wet += tone * (side.tone.Next(wet, pitch, kFlat).low - wet);
      const float mixed = level * (dry + mix * (wet - dry));
      sounds[s][n] = dry + on * (mixed - dry);
      peak = std::max(peak, std::abs(in));
    }
  }
  return peak;
}

}  // namespace audio
