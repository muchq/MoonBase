#include "domains/media/libs/audio/dsp/ladder.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

namespace audio {
namespace {

// Where a sound at full level sits on the curve of a stage: warm, and not yet dirty.
constexpr float kBias = 0.5f;

// Past 4, the feedback makes up for all that the stages take away.
float Feedback(float resonance) { return 4.15f * std::clamp(resonance, 0.0f, 1.0f); }

// How much of the input, less its feedback, and of what each stage makes of it is
// heard. The poles add up to the other types.
std::array<float, 5> Taps(FilterType type, FilterSlope slope) {
  const bool steep = slope != FilterSlope::k12;
  switch (type) {
    case FilterType::kHighPass:
      return steep ? std::array{1.0f, -4.0f, 6.0f, -4.0f, 1.0f}
                   : std::array{1.0f, -2.0f, 1.0f, 0.0f, 0.0f};
    case FilterType::kBandPass:
      return steep ? std::array{0.0f, 0.0f, 4.0f, -8.0f, 4.0f}
                   : std::array{0.0f, 2.0f, -2.0f, 0.0f, 0.0f};
    default:
      return steep ? std::array{0.0f, 0.0f, 0.0f, 0.0f, 1.0f}
                   : std::array{0.0f, 0.0f, 1.0f, 0.0f, 0.0f};
  }
}

// How much louder a low-pass is played into it, for the lows the feedback takes away.
float Fullness(FilterType type) { return type == FilterType::kLowPass ? 0.5f : 0.0f; }

// tanh(x) / x, near enough for a transistor.
float Slack(float x) {
  const float square = std::min(x * x, 100.0f);
  return ((square + 105.0f) * square + 945.0f) / ((15.0f * square + 420.0f) * square + 945.0f);
}

}  // namespace

// Each stage's saturation is taken from where it was a sample ago. What is left is
// linear, and so solved with no delay in the feedback.
float Ladder::Step(float in, float g, float feedback) {
  auto& s = stages_;
  const float t0 = g * Slack(in - feedback * s[3]);
  std::array<float, 4> t;
  for (size_t i = 0; i < t.size(); ++i) t[i] = g * Slack(s[i]);
  // A stage's output is (what goes in * push + s) * give.
  const std::array<float, 4> push{t0, t[0], t[1], t[2]};
  std::array<float, 4> give;
  float through = 1.0f, rest = 0.0f;
  for (size_t i = 0; i < t.size(); ++i) {
    give[i] = 1.0f / (1.0f + t[i]);
    through *= push[i] * give[i];
    rest = (rest * push[i] + s[i]) * give[i];
  }
  const float last = (through * in + rest) / (1.0f + feedback * through);
  const float fed = in - feedback * last;
  float heard = taps_[0].value() * fed;
  float signal = fed;
  for (size_t i = 0; i < t.size(); ++i) {
    const float out = (signal * push[i] + s[i]) * give[i];
    s[i] += 2.0f * (signal * push[i] - out * t[i]);
    heard += taps_[i + 1].value() * out;
    signal = out;
  }
  return heard;
}

float Ladder::Process(float in, const LadderSettings& settings, float sample_rate,
                      float smoothing) {
  const float coefficient = snap_ ? 1.0f : smoothing;
  snap_ = false;
  const auto taps = Taps(settings.type, settings.slope);
  for (size_t i = 0; i < taps.size(); ++i) taps_[i].Next(taps[i], coefficient);
  const float feedback = Feedback(settings.resonance);
  const float full = 1.0f + feedback * fullness_.Next(Fullness(settings.type), coefficient);

  const float g = std::tan(std::numbers::pi_v<float> *
                           std::clamp(settings.cutoff_hz / (2.0f * sample_rate), 1e-5f, 0.24f));
  const float drive = std::pow(10.0f, std::max(settings.drive_db, 0.0f) / 20.0f);
  std::copy_backward(ins_.begin(), ins_.end() - 1, ins_.end());
  ins_[0] = std::tanh(kBias * drive * full * in);
  // The sample between the middle two, and then the later of them.
  const float between = (9.0f * (ins_[1] + ins_[2]) - ins_[0] - ins_[3]) / 16.0f;
  std::copy_backward(outs_.begin(), outs_.end() - 2, outs_.end());
  outs_[1] = Step(between, g, feedback);
  outs_[0] = Step(ins_[1], g, feedback);
  const float out = (16.0f * outs_[3] + 9.0f * (outs_[2] + outs_[4]) - outs_[0] - outs_[6]) / 32.0f;
  // Some of the drive's loudness is taken back.
  return out / (kBias * std::pow(drive, 0.4f));
}

float Ladder::Magnitude(float hz, const LadderSettings& settings) {
  // In doubles, for what is left once the poles nearly cancel.
  using Complex = std::complex<double>;
  const Complex pole = 1.0 / Complex(1.0, static_cast<double>(hz / settings.cutoff_hz));
  Complex power = 1.0, heard = 0.0;
  for (float tap : Taps(settings.type, settings.slope)) {
    heard += static_cast<double>(tap) * power;
    power *= pole;
  }
  const float feedback = Feedback(settings.resonance);
  const Complex fed = 1.0 + static_cast<double>(feedback) * std::pow(pole, 4);
  const float drive = std::pow(10.0f, std::max(settings.drive_db, 0.0f) / 20.0f);
  return std::pow(drive, 0.6f) * (1.0f + feedback * Fullness(settings.type)) *
         static_cast<float>(std::abs(heard / fed));
}

}  // namespace audio
