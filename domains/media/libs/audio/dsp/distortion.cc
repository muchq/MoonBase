#include "domains/media/libs/audio/dsp/distortion.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace audio {
namespace {

// The area under tanh from 0.
double Area(double x) {
  return std::abs(x) + std::log1p(std::exp(-2.0 * std::abs(x))) - std::numbers::ln2;
}

// The highs go in this much louder than the lows, from here up.
constexpr float kSplitHz = 900.0f;
constexpr float kLows = 0.5f;
constexpr float kHighs = 3.4f;

constexpr float kDeepestDb = 30.0f;

}  // namespace

float Saturator::Next(float in) {
  const double x = static_cast<double>(in);
  const double area = Area(x);
  const double step = x - in_;
  // Too near the last to divide by how far it is.
  const double out = std::abs(step) < 1e-5 ? std::tanh((x + in_) / 2.0) : (area - area_) / step;
  in_ = x;
  area_ = area;
  return static_cast<float>(out);
}

float Distortion::Process(float in, const DistortionSettings& settings, float sample_rate) {
  const float bright =
      kLows * in + kHighs * split_.Next(in, Poles::Pitch(kSplitHz, sample_rate), 1.4f).high;
  const float amount = std::clamp(settings.amount, 0.0f, 1.0f);
  const float torn = saturator_.Next(std::pow(10.0f, kDeepestDb * amount / 20.0f) * bright);
  const float out = tone_.Next(torn, Poles::Pitch(settings.tone_hz, sample_rate), 1.1f).low;
  // The first little of it fades in.
  return std::lerp(in, out, std::min(8.0f * amount, 1.0f));
}

}  // namespace audio
