#include "domains/media/apps/trucks/sources.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace trucks {
namespace {

// How much of the way a one-pole low-pass goes each sample.
float OnePole(float hz, float sample_rate) {
  return 1.0f - std::exp(-2.0f * std::numbers::pi_v<float> * hz / sample_rate);
}

constexpr float kDarkHz = 300.0f;
constexpr float kBrightHz = 6000.0f;

// The Schmitt triggers are high for a little less than half of each cycle.
constexpr float kHigh = 0.48f;

}  // namespace

float Random::Share() {
  // SplitMix32.
  std::uint32_t mixed = state_ += 0x9e3779b9u;
  mixed = (mixed ^ (mixed >> 16)) * 0x21f0aaadu;
  mixed = (mixed ^ (mixed >> 15)) * 0x735a2d97u;
  mixed ^= mixed >> 15;
  return static_cast<float>(mixed >> 8) / static_cast<float>(1u << 24);
}

float Random::Signed() { return 2.0f * Share() - 1.0f; }

float Grains::Coloured(Side& side, float white, float colour, float sample_rate) {
  const float dark = OnePole(kDarkHz, sample_rate);
  const float bright = OnePole(kBrightHz, sample_rate);
  side.low += dark * (white - side.low);
  side.high += bright * (white - side.high);
  // Each as loud as the white noise it is made from.
  const auto left = [](float pole) { return pole / (2.0f - pole); };
  if (colour < 0.0f) return std::lerp(white, side.low / std::sqrt(left(dark)), -colour);
  return std::lerp(white, (white - side.high) / std::sqrt(1.0f - 2.0f * bright + left(bright)),
                   colour);
}

Wide Grains::Next(float rate, float colour, float sample_rate, Random& random) {
  const float chance = std::clamp(rate / sample_rate, 1e-6f, 1.0f);
  Wide grain;
  if (random.Share() < chance) {
    // Fewer are each louder, or they would be lost.
    const float loud = std::pow(chance, -0.35f);
    grain = {loud * random.Signed(), loud * random.Signed()};
  }
  colour = std::clamp(colour, -1.0f, 1.0f);
  return {Coloured(middle_, grain.middle, colour, sample_rate),
          Coloured(side_, grain.side, colour, sample_rate)};
}

void Cluster::Scatter(Random& random) {
  for (auto& square : squares_) square.Reset(static_cast<double>(random.Share()));
}

Wide Cluster::Next(Metal metal, float ratio, float sample_rate) {
  const auto& pitches = metal == Metal::k606 ? k606Hz : k808Hz;
  std::array<float, kSquares> out;
  for (size_t i = 0; i < kSquares; ++i)
    out[i] = squares_[i].Next(audio::Wave::kPulse,
                              std::min(ratio * pitches[i] / sample_rate, 0.45f), kHigh);
  if (metal == Metal::kBell) {
    const float share = 1.0f / std::numbers::sqrt2_v<float>;
    return {share * (out[4] + out[5]), share * (out[4] - out[5])};
  }
  if (metal == Metal::kRing) {
    const float share = 1.0f / std::numbers::sqrt3_v<float>;
    const float a = share * out[0] * out[1], b = share * out[2] * out[3],
                c = share * out[4] * out[5];
    return {a + b + c, a - b + c};
  }
  const float share = 1.0f / std::sqrt(static_cast<float>(kSquares));
  Wide sum;
  for (size_t i = 0; i < kSquares; ++i) {
    sum.middle += share * out[i];
    sum.side += i % 2 == 0 ? share * out[i] : -share * out[i];
  }
  return sum;
}

}  // namespace trucks
