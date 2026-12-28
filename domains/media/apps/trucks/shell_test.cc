#include "domains/media/apps/trucks/shell.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <vector>

#include "domains/media/libs/audio/testing/signal.h"

namespace trucks {
namespace {

using audio::testing::Peak;
using audio::testing::Tone;
constexpr float kRate = 48000.0f;

// Bessel's function of the first kind.
double J(int order, double x) {
  double term = 1.0, sum = 0.0;
  for (int i = 1; i <= order; ++i) term *= x / 2.0 / i;
  for (int k = 0; k < 40; ++k) {
    sum += term;
    term *= -x * x / 4.0 / ((k + 1.0) * (k + 1.0 + order));
  }
  return sum;
}

// A skin held at its rim rings where one of these is zero, the lowest at 2.4048.
TEST(ShellTest, TheDrumIsAnIdealSkin) {
  for (float ratio : Modes(Material::kDrum)) {
    double least = 1.0;
    for (int order = 0; order < 8; ++order)
      least = std::min(least, std::abs(J(order, 2.4048 * static_cast<double>(ratio))));
    EXPECT_LT(least, 0.002) << ratio;
  }
}

// A bar held nowhere rings where cos(x) cosh(x) = 1, at the square of x.
TEST(ShellTest, TheBarIsAnIdealBar) {
  for (float ratio : Modes(Material::kBar)) {
    const double x = 4.73004 * std::sqrt(static_cast<double>(ratio));
    EXPECT_NEAR(std::cos(x), 1.0 / std::cosh(x), 0.002) << ratio;
  }
}

TEST(ShellTest, ModesGoUpFromTheLowest) {
  for (size_t m = 0; m < kMaterials.size(); ++m) {
    const auto modes = Modes(static_cast<Material>(m));
    EXPECT_LE(modes.size(), kMostModes);
    EXPECT_EQ(modes.front(), 1.0f) << kMaterials[m];
    EXPECT_TRUE(std::ranges::is_sorted(modes, std::ranges::less_equal{})) << kMaterials[m];
  }
}

std::vector<float> Struck(Material material, float hz, float ring_s, float seconds,
                          float sample_rate = kRate) {
  Shell shell;
  std::vector<float> out(static_cast<size_t>(seconds * sample_rate));
  for (size_t i = 0; i < out.size(); ++i)
    out[i] = shell.Next(i == 0 ? 1.0f : 0.0f, material, hz, ring_s, sample_rate);
  return out;
}

TEST(ShellTest, RingsAtItsModesAndNotBetween) {
  for (size_t m = 0; m < kMaterials.size(); ++m) {
    const auto material = static_cast<Material>(m);
    const auto out = Struck(material, 200.0f, 3.0f, 1.0f);
    for (float ratio : Modes(material).first(3)) {
      const float at = Tone(out, 200.0f * ratio, kRate);
      EXPECT_GT(at, 10.0f * Tone(out, 200.0f * ratio * 1.12f, kRate)) << kMaterials[m] << ratio;
    }
  }
}

TEST(ShellTest, TakesAsLongAsAskedToFallBy60Db) {
  for (float sample_rate : {44100.0f, 96000.0f}) {
    for (float hz : {80.0f, 2000.0f}) {
      const auto out = Struck(Material::kBar, hz, 1.0f, 1.0f, sample_rate);
      const auto tone = [&](float from) {
        const auto start = out.begin() + static_cast<long>(from * sample_rate);
        return Tone({start, start + static_cast<long>(0.2f * sample_rate)}, hz, sample_rate);
      };
      EXPECT_NEAR(20.0f * std::log10(tone(0.2f) / tone(0.7f)), 30.0f, 1.5f) << hz;
    }
  }
}

TEST(ShellTest, TheHighModesDieFirst) {
  const auto out = Struck(Material::kPlate, 300.0f, 1.0f, 1.0f);
  const float high = 300.0f * Modes(Material::kPlate)[3];
  const auto balance = [&](size_t from) {
    const std::vector<float> part(out.begin() + static_cast<long>(from),
                                  out.begin() + static_cast<long>(from + 9600));
    return Tone(part, high, kRate) / Tone(part, 300.0f, kRate);
  };
  EXPECT_LT(balance(24000), 0.3f * balance(0));
}

// Whatever drives it, and however its pitch is thrown about.
TEST(ShellTest, StaysInRange) {
  for (size_t m = 0; m < kMaterials.size(); ++m) {
    Shell shell;
    float most = 0.0f;
    for (int i = 0; i < 48000; ++i) {
      const float hz = (i / 100) % 2 == 0 ? 40.0f : 9000.0f;
      const float in = 4.0f * std::sin(0.0262f * static_cast<float>(i));  // At 200 Hz.
      const float out =
          shell.Next(in, static_cast<Material>(m), i < 24000 ? 200.0f : hz, 8.0f, kRate);
      ASSERT_TRUE(std::isfinite(out));
      ASSERT_LE(std::abs(out), 1.0f);
      most = std::max(most, std::abs(out));
    }
    EXPECT_GT(most, 0.5f) << kMaterials[m];
  }
}

TEST(ShellTest, IsAsLoudAtAnySampleRate) {
  const auto loud = [](float sample_rate) {
    Shell shell;
    std::vector<float> out;
    for (int i = 0; i < static_cast<int>(sample_rate); ++i)
      out.push_back(shell.Next(0.002f * std::sin(static_cast<float>(i) * 1256.637f / sample_rate),
                               Material::kDrum, 200.0f, 0.05f, sample_rate));
    return Peak(out);
  };
  EXPECT_GT(loud(kRate), 0.002f);
  for (float sample_rate : {44100.0f, 96000.0f, 192000.0f})
    EXPECT_NEAR(loud(sample_rate) / loud(kRate), 1.0f, 0.03f) << sample_rate;
}

// Worked out from the equation for a free plate. The can's are STK's for a soft drink's.
TEST(ShellTest, ThePlateAndTheCanAreAsMeasured) {
  const auto near = [](Material material, std::vector<float> ratios) {
    const auto modes = Modes(material);
    ASSERT_EQ(modes.size(), ratios.size());
    for (size_t i = 0; i < ratios.size(); ++i) EXPECT_NEAR(modes[i], ratios[i], 0.002f) << i;
  };
  near(Material::kPlate, {1.0f, 1.723f, 2.327f, 3.898f, 4.091f, 6.283f, 6.698f, 7.318f});
  near(Material::kCan,
       {1.0f, 1025.0f / 370.0f, 1424.0f / 370.0f, 2149.0f / 370.0f, 3596.0f / 370.0f});
}

// Lower, but with no more in it than it was struck with.
TEST(ShellTest, IsNoLouderForBeingRetunedAsItRings) {
  Shell shell;
  float before = 0.0f, after = 0.0f;
  for (int i = 0; i < 24000; ++i) {
    const float hz = i < 2400 ? 4000.0f : 125.0f;
    const float out = std::abs(shell.Next(i < 24 ? 0.5f : 0.0f, Material::kDrum, hz, 2.0f, kRate));
    (i < 2400 ? before : after) = std::max(i < 2400 ? before : after, out);
  }
  EXPECT_GT(before, 0.001f);
  EXPECT_LT(after, 1.5f * before);
}

// As loud a hit on something that rings for longer is still about as loud.
TEST(ShellTest, ALongRingIsNotAQuietOne) {
  const float brief = Peak(Struck(Material::kDrum, 200.0f, 0.1f, 0.5f));
  const float lasting = Peak(Struck(Material::kDrum, 200.0f, 6.0f, 0.5f));
  EXPECT_NEAR(20.0f * std::log10(lasting / brief), 0.0f, 3.0f);
}

}  // namespace
}  // namespace trucks
