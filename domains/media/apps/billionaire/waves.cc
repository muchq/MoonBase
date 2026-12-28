#include "domains/media/apps/billionaire/waves.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

namespace billionaire {
namespace {

constexpr double kPi = std::numbers::pi;

// How much of a partial a wave has: of its sine, and of its cosine. All are about as
// loud, and in step with the first partial.
struct Partial {
  double sine = 0.0, cosine = 0.0;
};
Partial PartialOf(Wave wave, int n) {
  const bool odd = n % 2 == 1;
  switch (wave) {
    case Wave::kSine:
      return {.sine = n == 1 ? 1.0 : 0.0};
    case Wave::kHalf:
      if (n == 1) return {.sine = 0.75};
      return {.cosine = odd ? 0.0 : -3.0 / (kPi * (n * n - 1))};
    case Wave::kTriangle:
      return {.sine = odd ? (n % 4 == 1 ? 8.0 : -8.0) / (kPi * kPi * n * n) : 0.0};
    case Wave::kSaw:
      return {.sine = (odd ? 2.0 : -2.0) / (kPi * n)};
    case Wave::kSquare:
      return {.sine = odd ? 3.0 / (kPi * n) : 0.0};
  }
  return {};
}

}  // namespace

const Waves& Waves::Get() {
  static const Waves waves;
  return waves;
}

Waves::Waves() {
  std::vector<double> sine(kLength);
  for (size_t i = 0; i < kLength; ++i)
    sine[i] = std::sin(2.0 * kPi * static_cast<double>(i) / kLength);
  for (size_t w = 0; w < tables_.size(); ++w) {
    std::vector<double> sum(kLength);
    int n = 1;
    for (size_t t = 0; t < tables_[w].size(); ++t) {
      for (; n <= 1 << t; ++n) {
        const Partial partial = PartialOf(static_cast<Wave>(w), n);
        const auto step = static_cast<size_t>(n);
        for (size_t i = 0; i < kLength; ++i)
          sum[i] += partial.sine * sine[step * i % kLength] +
                    partial.cosine * sine[(step * i + kLength / 4) % kLength];
      }
      Table& table = tables_[w][t];
      double steepest = 0.0;
      for (size_t i = 0; i <= kLength; ++i) {
        table.samples[i] = static_cast<float>(sum[i % kLength]);
        steepest = std::max(steepest, std::abs(sum[(i + 1) % kLength] - sum[i % kLength]));
      }
      table.steepest = static_cast<float>(steepest * kLength / (2.0 * kPi));
    }
  }
}

float Waves::Part::At(double cycles) const {
  const double place = (cycles - std::floor(cycles)) * kLength;
  const auto at = std::min(static_cast<size_t>(place), static_cast<size_t>(kLength - 1));
  const auto past = static_cast<float>(place - static_cast<double>(at));
  return std::lerp(std::lerp(fewer[at], fewer[at + 1], past),
                   std::lerp(more[at], more[at + 1], past), mix);
}

Waves::Part Waves::With(Wave wave, float partials) const {
  const auto& tables = tables_[static_cast<size_t>(wave)];
  // The last come in over an octave more.
  const float octaves = std::log2(std::clamp(partials, 1.0f, 2.0f * kMost));
  const size_t whole = std::min(static_cast<size_t>(octaves), tables.size() - 1);
  // Never more than there is room for: what is coming in is what already fits.
  const Table& more = tables[whole];
  const Table& fewer = tables[whole > 0 ? whole - 1 : 0];
  const float mix = octaves - static_cast<float>(whole);
  return {fewer.samples.data(), more.samples.data(), mix,
          std::lerp(fewer.steepest, more.steepest, mix)};
}

}  // namespace billionaire
