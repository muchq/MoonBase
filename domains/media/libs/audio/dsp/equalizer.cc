#include "domains/media/libs/audio/dsp/equalizer.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace audio {
namespace {

constexpr double kPi = std::numbers::pi;
constexpr double kSmoothQ = 1.0 / std::numbers::sqrt2;
// How sharp each stage of a cut is, for 12, 24 and 48 dB an octave (Butterworth's).
// The last is the one that bends with the width.
constexpr double kCutQ[3][4] = {
    {kSmoothQ}, {0.541196100, 1.306562965}, {0.509795579, 0.601344887, 0.899976223, 2.562915448}};
constexpr double kQuickest = 0.004;  // Seconds, for what is left to fall by a factor of e.
// A move is heard two of kQuickest after this, as the filters follow it.
constexpr double kAttack = 0.003;
constexpr double kRelease = 0.12;
constexpr double kHighest = 0.47;      // Of the sample rate, for a band.
constexpr double kMovingTail = 0.15;   // Seconds until a move is over.
constexpr double kLoudest = 10'000.0;  // Of a sample that comes in.
const double kSixtyDb = std::log(1000.0);

// z^2 + a1 z + a2 over the zeros: (b0 z^2 + b1 z + b2) / (z^2 + a1 z + a2).
struct Biquad {
  double b0, b1, b2, a1, a2;
  Biquad Inverse() const { return {1.0 / b0, a1 / b0, a2 / b0, b1 / b0, b2 / b0}; }
  Biquad Louder(double gain) const { return {b0 * gain, b1 * gain, b2 * gain, a1, a2}; }
};

// Two-pole filters whose curve is matched to the textbook one, after Vicanek's "Matched
// Second Order Digital Filters": the poles are where the textbook ones land, and the
// zeros go where the curve is right at chosen frequencies. Squared, the curve is
//   (B0 c + B1 s + 4 B2 c s) / (A0 c + A1 s + 4 A2 c s)
// where s = sin^2(w/2) and c = 1 - s.
class Match {
 public:
  Match(double w, double q) {
    const double damping = 0.5 / q, fall = std::exp(-damping * w);
    const double turn = damping < 1.0 ? std::cos(std::sqrt(1.0 - damping * damping) * w)
                                      : std::cosh(std::sqrt(damping * damping - 1.0) * w);
    a1_ = -2.0 * fall * turn;
    a2_ = fall * fall;
    A0_ = Square(1.0 + a1_ + a2_);
    A1_ = Square(1.0 - a1_ + a2_);
    A2_ = -4.0 * a2_;
  }

  // Right at 0, and at w both how high it is and, for a peak there, that it is one.
  Biquad Peak(double w, double power) const {
    const double s = Sine(w), c = 1.0 - s;
    const double height = Under(s) * power;
    const double lean = (A1_ - A0_ + 4.0 * (c - s) * A2_) * power;
    const double B2 = (height - lean * s - A0_) / (4.0 * s * s);
    return Zeros(A0_, lean + A0_ - 4.0 * (c - s) * B2, B2);
  }
  // Right at 0 and at two others.
  Biquad Through(double at_0, double w1, double power1, double w2, double power2) const {
    const double B0 = A0_ * at_0;
    const double s1 = Sine(w1), c1 = 1.0 - s1, s2 = Sine(w2), c2 = 1.0 - s2;
    const double r1 = (Under(s1) * power1 - B0 * c1) / s1;
    const double r2 = (Under(s2) * power2 - B0 * c2) / s2;
    const double B2 = (r1 - r2) / (4.0 * (c1 - c2));
    return Zeros(B0, r1 - 4.0 * c1 * B2, B2);
  }
  // Nothing at 0, and right at w.
  Biquad FromNothing(double w, double power) const {
    const double s = Sine(w), b = std::sqrt(Under(s) * power) / (4.0 * s);
    return {b, -2.0 * b, b, a1_, a2_};
  }

 private:
  static double Square(double x) { return x * x; }
  static double Sine(double w) { return Square(std::sin(w / 2.0)); }
  double Under(double s) const { return A0_ * (1.0 - s) + A1_ * s + 4.0 * A2_ * (1.0 - s) * s; }
  Biquad Zeros(double B0, double B1, double B2) const {
    const double low = std::sqrt(B0), high = std::sqrt(std::max(B1, 0.0));
    const double middle = 0.5 * (low + high);
    // Far below the top, rounding can put it where no zeros go.
    B2 = std::max(B2, -middle * middle);
    const double b0 = 0.5 * (middle + std::sqrt(middle * middle + B2));
    return {b0, 0.5 * (low - high), -B2 / (4.0 * b0), a1_, a2_};
  }

  double a1_, a2_;
  double A0_, A1_, A2_;  // NOLINT(readability-identifier-naming): the paper's names.
};

// A boost, whose opposite is exactly the cut.
Biquad Bell(double w, double q, double boost_db) {
  const double half = std::pow(10.0, boost_db / 40.0);
  return Match(w, q * half).Peak(w, half * half * half * half);
}

// A boost of what is below w. The other three shelves are this one, upside down or with
// everything moved up or down, and so just as close to theirs.
Biquad LowShelf(double w, double q, double boost_db) {
  const double a = std::pow(10.0, boost_db / 40.0);
  const auto power = [&](double at) {
    const double x = (at / w) * (at / w), bend = a * x / (q * q);
    return a * a * ((a - x) * (a - x) + bend) / ((1.0 - a * x) * (1.0 - a * x) + bend);
  };
  // The other place is where it has nearly landed.
  const double other = std::max(std::min(w * std::sqrt(a), kPi), 1.02 * w);
  return Match(w / std::sqrt(a), q).Through(a * a * a * a, w, power(w), other, power(other));
}

Biquad HighCut(double w, double q) {
  const auto power = [&](double at) {
    const double x = (at / w) * (at / w);
    return 1.0 / ((1.0 - x) * (1.0 - x) + x / (q * q));
  };
  // Being right at the very top costs more than it is worth when that is close.
  const double other = w > kPi / 2.0 ? 0.6 * w : kPi;
  return Match(w, q).Through(1.0, w, q * q, other, power(other));
}

Biquad LowCut(double w, double q) { return Match(w, q).FromNothing(w, q * q); }

EqualizerStage AsStage(const Biquad& z) {
  const double at_0 = 1.0 + z.a1 + z.a2, at_top = 1.0 - z.a1 + z.a2;
  const double scale = 4.0 / at_top, pitch = std::sqrt(at_0 / at_top);
  const double damping = (1.0 - z.a2) * scale / (2.0 * pitch);
  const double high = scale * (z.b0 - z.b1 + z.b2) / 4.0;
  const double low = (z.b0 + z.b1 + z.b2) / at_0;
  const double band = (z.b0 - z.b2) * scale / (2.0 * pitch);
  return {pitch, damping, high, low - high, band - high * damping};
}

Biquad Shape(const EqualizerBand& band, double w) {
  const double q = SharpnessOf(band.octaves), boost = std::abs(band.gain_db);
  const bool up = band.gain_db > 0.0f;
  if (band.shape == BandShape::kBell) {
    const Biquad bell = Bell(w, q, boost);
    return up ? bell : bell.Inverse();
  }
  // Bent less than a cut would be, as one of the whole width has a bump of many dB.
  const Biquad shelf = LowShelf(w, kSmoothQ * std::cbrt(q / kSmoothQ), boost);
  const double gain = std::pow(10.0, boost / 20.0);
  if (band.shape == BandShape::kLowShelf) return up ? shelf : shelf.Inverse();
  return up ? shelf.Inverse().Louder(gain) : shelf.Louder(1.0 / gain);
}

bool CanMove(const EqualizerBand& band) {
  return band.on && band.range_db != 0.0f && !IsCut(band.shape);
}

bool IsOn(const EqualizerBand& band, StereoPart part) {
  return part == StereoPart::kMid ? band.on_mid : band.on_side;
}

double Power(const EqualizerStage& stage, double tan) {
  const double u = tan / stage.pitch, rest = 1.0 - u * u;
  const double over = stage.dry * rest + stage.low;
  const double over_turned = (stage.dry * stage.damping + stage.band) * u;
  const double under = stage.damping * u;
  return (over * over + over_turned * over_turned) / (rest * rest + under * under);
}
double Tangent(float hz, float sample_rate) {
  return std::tan(kPi * std::min(static_cast<double>(hz) / sample_rate, 0.4999));
}
float PowerDb(double power) { return static_cast<float>(10.0 * std::log10(power + 1e-30)); }

double Seconds(const EqualizerStage& stage, float sample_rate) {
  const double g = stage.pitch, k = stage.damping;
  const double all = 1.0 + g * k + g * g;
  const double middle = (1.0 - g * g) / all, square = (1.0 - g * k + g * g) / all;
  const double apart = middle * middle - square;
  const double radius =
      apart > 0.0 ? std::abs(middle) + std::sqrt(apart) : std::sqrt(std::max(square, 0.0));
  const double loudest = std::max({1.0, std::abs(stage.dry), std::abs(stage.dry + stage.low),
                                   std::hypot(stage.low, stage.dry * k + stage.band) / k});
  return (kSixtyDb + std::log(loudest)) / (-std::log(std::max(radius, 1e-9)) * sample_rate);
}

}  // namespace

double SharpnessOf(double octaves) { return 0.5 / std::sinh(std::numbers::ln2 / 2.0 * octaves); }

double OctavesOf(double sharpness) { return 2.0 / std::numbers::ln2 * std::asinh(0.5 / sharpness); }

EqualizerStages DesignBand(const EqualizerBand& band, float sample_rate) {
  const double w = 2.0 * kPi * std::min(static_cast<double>(band.hz) / sample_rate, kHighest);
  EqualizerStages stages;
  if (IsCut(band.shape)) {
    const auto slope = static_cast<size_t>(band.slope);
    const size_t count = size_t{1} << slope;
    for (size_t i = 0; i < count; ++i) {
      double q = kCutQ[slope][i];
      if (i + 1 == count) q *= SharpnessOf(band.octaves) / kSmoothQ;
      stages[i] = AsStage(band.shape == BandShape::kLowCut ? LowCut(w, q) : HighCut(w, q));
    }
    std::fill(stages.begin() + static_cast<std::ptrdiff_t>(count), stages.end(), stages[0]);
    for (size_t i = band.on ? count : 0; i < stages.size(); ++i) stages[i].Rest();
  } else {
    stages.fill(AsStage(Shape(band, w)));
    for (size_t i = band.on && band.gain_db != 0.0f ? 1 : 0; i < stages.size(); ++i)
      stages[i].Rest();
  }
  return stages;
}

EqualizerCurve::EqualizerCurve(const EqualizerSettings& settings, float sample_rate)
    : settings_(settings), sample_rate_(sample_rate) {
  for (size_t i = 0; i < bands_.size(); ++i) bands_[i] = DesignBand(settings.bands[i], sample_rate);
}

float EqualizerCurve::Db(StereoPart part, float hz) const {
  const double tan = Tangent(hz, sample_rate_);
  double power = 1.0;
  for (size_t i = 0; i < bands_.size(); ++i) {
    if (!IsOn(settings_.bands[i], part)) continue;
    for (const EqualizerStage& stage : bands_[i])
      if (!stage.Idle()) power *= Power(stage, tan);
  }
  return PowerDb(power);
}

float EqualizerCurve::Db(size_t band, float hz) const {
  const double tan = Tangent(hz, sample_rate_);
  double power = 1.0;
  for (const EqualizerStage& stage : bands_[band])
    if (!stage.Idle()) power *= Power(stage, tan);
  return PowerDb(power);
}

void Equalizer::Glide::Aim(double target, double share) {
  now = next;
  eased += share * (target - eased);
  next += share * (eased - next);
  if (std::abs(target - eased) + std::abs(target - next) < 1e-5) next = eased = target;
}

void Equalizer::Mover::Prepare(float sample_rate, int interval) {
  sample_rate_ = sample_rate;
  attack_ = 1.0 - std::exp(-interval / (kAttack * sample_rate));
  release_ = 1.0 - std::exp(-interval / (kRelease * sample_rate));
  amplitude_.Prepare(sample_rate);
  Reset();
}

void Equalizer::Mover::Reset() {
  poles_ = {};
  amplitude_.Reset();
  loudest_ = 0.0f;
  db_ = 0.0;
  Tune(tuned_);
}

void Equalizer::Mover::Tune(const EqualizerBand& band) {
  tuned_ = band;
  // Up to where the filters go, and as wide as a bell is, which a plain filter isn't near the top.
  const auto pitch = [this](double hz, double most) {
    return std::tan(kPi * std::min(hz / sample_rate_, most));
  };
  const double middle = pitch(band.hz, kHighest), ratio = std::exp2(0.5 * band.octaves);
  pitch_ = static_cast<float>(middle);
  damping_ = static_cast<float>(
      band.shape == BandShape::kBell
          ? (pitch(band.hz * ratio, 0.49) - pitch(band.hz / ratio, 0.49)) / middle
          : 1.0 / kSmoothQ);
}

void Equalizer::Mover::Hear(const EqualizerBand& band, const double* left, const double* right,
                            int samples) {
  if (!CanMove(band) || (right == nullptr && !band.on_mid)) {
    // So that what it heard before isn't heard again.
    poles_ = {};
    amplitude_.Reset();
    return;
  }
  if (band != tuned_) Tune(band);
  const auto within = [&](float in, std::array<Poles, 2>& poles) {
    for (Poles& two : poles) {
      const Poles::Parts parts = two.Next(in, pitch_, damping_);
      in = band.shape == BandShape::kBell       ? parts.band * damping_
           : band.shape == BandShape::kLowShelf ? parts.low
                                                : parts.high;
    }
    return in;
  };
  const bool both = right == nullptr || (band.on_mid && band.on_side);
  for (int i = 0; i < samples; ++i) {
    const double other = right != nullptr ? right[i] : 0.0;
    const double first = both          ? left[i]
                         : band.on_mid ? 0.5 * (left[i] + other)
                                       : 0.5 * (left[i] - other);
    const double second = both ? other : 0.0;
    const float a = within(static_cast<float>(first), poles_[0]);
    const float b = within(static_cast<float>(second), poles_[1]);
    loudest_ = std::max(loudest_, amplitude_.Next(a, b));
  }
}

bool Equalizer::Mover::Move(const EqualizerBand& band) {
  double to = 0.0;
  if (CanMove(band)) {
    const double over = 20.0 * std::log10(loudest_ + 1e-9) - band.threshold_db;
    const double x = std::clamp(over / band.SpanDb(), 0.0, 1.0);
    to = band.range_db * x * x * (3.0 - 2.0 * x);
  }
  loudest_ = 0.0f;
  if (db_ == to) return false;
  db_ += (std::abs(to) > std::abs(db_) ? attack_ : release_) * (to - db_);
  if (std::abs(to - db_) < 1e-4) db_ = to;
  return true;
}

void Equalizer::Prepare(float sample_rate) {
  sample_rate_ = sample_rate;
  interval_ = std::clamp(static_cast<int>(std::lround(sample_rate / 3000.0f)), 1, kMostInterval);
  share_ = 1.0 - std::exp(-interval_ / (kQuickest * sample_rate));
  for (Band& band : bands_) band.mover.Prepare(sample_rate, interval_);
  Reset();
}

void Equalizer::Reset() {
  for (Band& band : bands_) {
    band.states = {};
    band.apart = false;
    band.mover.Reset();
  }
  at_ = 0;
  fresh_ = true;
}

std::array<EqualizerStages, 2> Equalizer::Designs(const EqualizerBand& band) const {
  const EqualizerStages stages = DesignBand(band, sample_rate_);
  EqualizerStages resting = stages;
  for (EqualizerStage& stage : resting) stage.Rest();
  return {band.on_mid ? stages : resting, band.on_side ? stages : resting};
}

void Equalizer::Aim(Band& band, const EqualizerBand& target) {
  const double pitch = std::log2(target.hz), width = std::log2(target.octaves);
  const double gain = target.gain_db;
  if (fresh_) {
    band.pitch = pitch, band.gain_db = gain, band.width = width;
    const auto to = Designs(target);
    for (size_t i = 0; i < to.size(); ++i) band.ways[i] = {to[i], to[i], to[i]};
    band.target = target;
    band.moving = false;
    band.alike = band.ways[0].next == band.ways[1].next;
    band.still = true;
    return;
  }
  const bool moved = band.mover.Move(target);
  if (band.still && !moved && target == band.target) return;
  for (Band::Way& way : band.ways) way.now = way.next;
  band.still = !band.moving && !moved && target == band.target;
  if (band.still) {
    band.alike = band.ways[0].next == band.ways[1].next;
    return;
  }
  band.target = target;
  // The controls move, and the filters follow them, so that a change of shape or
  // switching off is as smooth as a turn of a knob.
  const auto near = [this](double& value, double to) {
    value += share_ * (to - value);
    if (std::abs(to - value) < 1e-4) value = to;
  };
  near(band.pitch, pitch);
  near(band.gain_db, gain);
  near(band.width, width);
  const bool there = band.pitch == pitch && band.gain_db == gain && band.width == width;
  EqualizerBand on_the_way = target;
  if (!there) {
    on_the_way.hz = static_cast<float>(std::exp2(band.pitch));
    on_the_way.gain_db = static_cast<float>(band.gain_db);
    on_the_way.octaves = static_cast<float>(std::exp2(band.width));
  }
  on_the_way.gain_db += static_cast<float>(band.mover.db());
  const auto to = Designs(on_the_way);
  const auto follow = [this](double& eased, double& value, double aim) {
    eased += share_ * (aim - eased);
    value += share_ * (eased - value);
    return std::abs(aim - eased) + std::abs(aim - value) <= 1e-5 * (1.0 + std::abs(aim));
  };
  bool arrived = there;
  for (size_t w = 0; w < to.size(); ++w)
    for (size_t i = 0; i < to[w].size(); ++i)
      for (double EqualizerStage::*part :
           {&EqualizerStage::pitch, &EqualizerStage::damping, &EqualizerStage::dry,
            &EqualizerStage::low, &EqualizerStage::band})
        arrived = follow(band.ways[w].eased[i].*part, band.ways[w].next[i].*part, to[w][i].*part) &&
                  arrived;
  if (arrived)
    for (size_t w = 0; w < to.size(); ++w) band.ways[w].next = band.ways[w].eased = to[w];
  band.moving = !arrived;
  band.alike = band.ways[0].now == band.ways[1].now && band.ways[0].next == band.ways[1].next;
}

void Equalizer::Aim(const EqualizerSettings& settings) {
  for (size_t i = 0; i < bands_.size(); ++i) Aim(bands_[i], settings.bands[i]);
  const double output = std::pow(10.0, settings.output_db / 20.0);
  const double wet = settings.bypassed ? 0.0 : 1.0;
  if (fresh_) {
    output_.Snap(output);
    wet_.Snap(wet);
  } else {
    output_.Aim(output, share_);
    wet_.Aim(wet, share_);
  }
  fresh_ = false;
}

void Equalizer::Run(const EqualizerStage& now, const EqualizerStage& next, State& state,
                    double* sound, int samples) const {
  double low = state.low, band = state.band;
  // Trapezoids, which stay stable whatever pitch and damping do.
  const auto step = [&](double in, const EqualizerStage& s, double share) {
    const double middle = share * (band + s.pitch * (in - low));
    const double bottom = low + s.pitch * middle;
    band = 2.0 * middle - band;
    low = 2.0 * bottom - low;
    return s.dry * in + s.low * bottom + s.band * middle;
  };
  if (now == next) {
    const double share = 1.0 / (1.0 + now.pitch * (now.pitch + now.damping));
    for (int i = 0; i < samples; ++i) sound[i] = step(sound[i], now, share);
  } else {
    for (int i = 0; i < samples; ++i) {
      const double along = static_cast<double>(at_ + i + 1) / interval_;
      const auto between = [along](double from, double to) { return from + along * (to - from); };
      const EqualizerStage s{between(now.pitch, next.pitch), between(now.damping, next.damping),
                             between(now.dry, next.dry), between(now.low, next.low),
                             between(now.band, next.band)};
      sound[i] = step(sound[i], s, 1.0 / (1.0 + s.pitch * (s.pitch + s.damping)));
    }
  }
  state = {.band = band, .low = low};
}

void Equalizer::Run(Band& band, double* left, double* right, int samples) const {
  // The same filters on the left and right do as much to the mid and side, and what they
  // remember turns from one to the other just as the sound does. So nothing is heard of it.
  const bool apart = right != nullptr && !band.alike;
  if (apart != band.apart) {
    const double share = apart ? 0.5 : 1.0;
    for (size_t s = 0; s < band.states[0].size(); ++s) {
      State &a = band.states[0][s], &b = band.states[1][s];
      const State sum{share * (a.band + b.band), share * (a.low + b.low)};
      b = {share * (a.band - b.band), share * (a.low - b.low)};
      a = sum;
    }
    band.apart = apart;
  }
  const auto turn = [&](double share) {
    for (int i = 0; i < samples; ++i) {
      const double sum = share * (left[i] + right[i]);
      right[i] = share * (left[i] - right[i]);
      left[i] = sum;
    }
  };
  if (apart) turn(0.5);
  const std::array<double*, 2> sounds{left, right};
  for (size_t side = 0; side < (right != nullptr ? 2u : 1u); ++side) {
    const Band::Way& way = band.ways[apart ? side : 0];
    for (size_t s = 0; s < way.now.size(); ++s) {
      if (way.now[s].Idle() && way.next[s].Idle())
        band.states[side][s] = {};
      else
        Run(way.now[s], way.next[s], band.states[side][s], sounds[side], samples);
    }
  }
  if (apart) turn(1.0);
}

void Equalizer::Process(const EqualizerSettings& settings, float* left, float* right, int samples) {
  const std::array<float*, 2> sides{left, right};
  const size_t count = right != nullptr ? 2 : 1;
  for (int done = 0; done < samples;) {
    if (at_ == 0) Aim(settings);
    const int size = std::min(interval_ - at_, samples - done);
    std::array<std::array<double, kMostInterval>, 2> dry, wet;
    for (size_t side = 0; side < count; ++side)
      for (int i = 0; i < size; ++i) {
        const double in = sides[side][done + i];
        wet[side][i] = dry[side][i] = std::isnan(in) ? 0.0 : std::clamp(in, -kLoudest, kLoudest);
      }
    for (size_t i = 0; i < bands_.size(); ++i)
      bands_[i].mover.Hear(settings.bands[i], dry[0].data(), count == 2 ? dry[1].data() : nullptr,
                           size);
    for (Band& band : bands_) Run(band, wet[0].data(), count == 2 ? wet[1].data() : nullptr, size);
    for (size_t side = 0; side < count; ++side)
      for (int i = 0; i < size; ++i) {
        const double along = static_cast<double>(at_ + i + 1) / interval_;
        const double level = output_.now + along * (output_.next - output_.now);
        const double share = wet_.now + along * (wet_.next - wet_.now);
        sides[side][done + i] =
            static_cast<float>(share * level * wet[side][i] + (1.0 - share) * dry[side][i]);
      }
    at_ = (at_ + size) % interval_;
    done += size;
  }
}

double Equalizer::Tail(const EqualizerSettings& settings, float sample_rate) {
  double seconds = 0.0, slowest = 0.0;
  for (const EqualizerBand& band : settings.bands) {
    EqualizerBand moved = band;
    if (CanMove(band)) moved.gain_db += band.range_db;
    double still = 0.0, loud = 0.0;
    for (const auto& [each, sum] : {std::pair{&band, &still}, {&moved, &loud}})
      for (const EqualizerStage& stage : DesignBand(*each, sample_rate)) {
        if (stage.Idle()) continue;
        const double ring = Seconds(stage, sample_rate);
        *sum += ring;
        slowest = std::max(slowest, ring);
      }
    seconds += std::max(still, loud);
  }
  const double louder = std::max(settings.output_db / 60.0, 0.0);
  return kMovingTail + seconds + louder * slowest;
}

}  // namespace audio
