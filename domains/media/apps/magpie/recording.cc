#include "domains/media/apps/magpie/recording.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <utility>

#include "domains/media/libs/audio/dsp/level.h"

namespace magpie {
namespace {

using audio::Frame;

constexpr int kReach = 16;    // Samples weighed up on either side.
constexpr int kPhases = 256;  // Places between two samples.
constexpr int kWidths = 12;   // Steps between a sound as it is and one an octave up.

// A windowed sinc for each width, at each place. The first width leaves a sound alone.
class Kernel {
 public:
  using Weights = std::array<float, 2 * kReach>;

  static const Kernel& Get() {
    static const Kernel kernel;
    return kernel;
  }

  // For a place `along` from one sample to the next, stepping by 1 to 2.
  Weights At(float along, float step) const {
    const auto width = static_cast<size_t>(std::ceil(kWidths * std::log2(step) - 0.001f));
    const auto& phases = weights_[std::min<size_t>(width, kWidths)];
    const float place = along * kPhases;
    const auto from = std::min(static_cast<size_t>(place), size_t{kPhases - 1});
    const float share = place - static_cast<float>(from);
    Weights weights;
    for (size_t i = 0; i < weights.size(); ++i)
      weights[i] = phases[from][i] + share * (phases[from + 1][i] - phases[from][i]);
    return weights;
  }

 private:
  Kernel() : weights_(kWidths + 1) {
    constexpr double kPi = std::numbers::pi;
    for (int width = 0; width <= kWidths; ++width) {
      const double cutoff = std::exp2(-static_cast<double>(width) / kWidths);
      for (int phase = 0; phase <= kPhases; ++phase) {
        Weights& weights = weights_[static_cast<size_t>(width)][static_cast<size_t>(phase)];
        double total = 0.0;
        std::array<double, 2 * kReach> exact;
        for (int i = 0; i < 2 * kReach; ++i) {
          const double away = i - (kReach - 1) - static_cast<double>(phase) / kPhases;
          const double x = kPi * cutoff * away;
          const double sinc = std::abs(x) < 1e-9 ? 1.0 : std::sin(x) / x;
          const double window = 0.5 + 0.5 * std::cos(kPi * std::min(std::abs(away) / kReach, 1.0));
          total += exact[static_cast<size_t>(i)] = sinc * window;
        }
        // A steady level stays as it is.
        for (size_t i = 0; i < weights.size(); ++i)
          weights[i] = static_cast<float>(exact[i] / total);
      }
    }
  }

  std::vector<std::array<Weights, kPhases + 1>> weights_;
};

// `step` is from 1 to 2.
Frame Read(const Samples& samples, double position, float step) {
  const double whole = std::floor(position);
  const auto size = static_cast<double>(samples.left.size());
  if (!(whole > -kReach && whole < size + kReach)) return {};
  const auto weights = Kernel::Get().At(static_cast<float>(position - whole), step);
  const auto first = static_cast<std::ptrdiff_t>(whole) - (kReach - 1);
  const auto from = std::max<std::ptrdiff_t>(-first, 0);
  const auto to = std::min<std::ptrdiff_t>(static_cast<std::ptrdiff_t>(size) - first, 2 * kReach);
  const auto weigh = [&](const std::vector<float>& side) {
    float sum = 0.0f;
    for (std::ptrdiff_t i = from; i < to; ++i)
      sum += weights[static_cast<size_t>(i)] * side[static_cast<size_t>(first + i)];
    return sum;
  };
  const float left = weigh(samples.left);
  return {left, samples.right.empty() ? left : weigh(samples.right)};
}

}  // namespace

Recording::Recording(Samples samples) {
  if (!samples.right.empty()) samples.right.resize(samples.left.size());
  for (auto* side : {&samples.left, &samples.right})
    for (float& sample : *side) sample = audio::Clean(sample);
  levels_.push_back(std::move(samples));
  while (levels_.back().left.size() > 1) {
    const Samples& above = levels_.back();
    const size_t half = above.left.size() / 2;
    Samples below{.left = std::vector<float>(half),
                  .right = std::vector<float>(above.right.empty() ? 0 : half),
                  .rate = above.rate / 2.0f};
    for (size_t i = 0; i < half; ++i) {
      const Frame frame = Read(above, 2.0 * static_cast<double>(i), 2.0f);
      below.left[i] = frame.left;
      if (!below.right.empty()) below.right[i] = frame.right;
    }
    levels_.push_back(std::move(below));
  }
}

Frame Recording::At(double position, double step) const {
  size_t level = 0;
  while (step > 2.0 && level + 1 < levels_.size()) {
    step /= 2.0;
    position /= 2.0;
    ++level;
  }
  return Read(levels_[level], position, static_cast<float>(std::clamp(step, 1.0, 2.0)));
}

Samples Shiny() {
  struct Partial {
    float ratio, level, half_life_s;
  };
  // Of a bar that is free at both ends, with two of them doubled to shimmer.
  constexpr std::array<Partial, 7> kPartials{{{1.0f, 0.42f, 0.55f},
                                              {1.004f, 0.18f, 0.5f},
                                              {2.756f, 0.2f, 0.24f},
                                              {2.763f, 0.08f, 0.22f},
                                              {5.404f, 0.1f, 0.1f},
                                              {8.933f, 0.05f, 0.05f},
                                              {13.34f, 0.03f, 0.025f}}};
  constexpr float kMiddleC = 261.6256f, kSeconds = 4.0f, kEnd = 0.25f;
  Samples samples;
  samples.left.resize(static_cast<size_t>(kSeconds * samples.rate));
  for (size_t i = 0; i < samples.left.size(); ++i) {
    const float t = static_cast<float>(i) / samples.rate;
    float sum = 0.0f;
    for (const auto& [ratio, level, half_life] : kPartials)
      sum += level * std::exp2(-t / half_life) *
             std::sin(2.0f * std::numbers::pi_v<float> * std::fmod(kMiddleC * ratio * t, 1.0f));
    samples.left[i] = 0.9f * sum * std::min((kSeconds - t) / kEnd, 1.0f);
  }
  return samples;
}

Samples AtFullLevel(Samples samples) {
  constexpr float kMost = 100.0f;
  float loudest = 0.0f;
  for (auto* side : {&samples.left, &samples.right})
    for (float& sample : *side) {
      sample = std::isfinite(sample) ? sample : 0.0f;
      loudest = std::max(loudest, std::abs(sample));
    }
  if (loudest == 0.0f) return samples;
  const float gain = std::min(1.0f / loudest, kMost);
  for (auto* side : {&samples.left, &samples.right})
    for (float& sample : *side) sample *= gain;
  return samples;
}

}  // namespace magpie
