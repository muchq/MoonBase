#include "domains/media/apps/magpie/effects.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <vector>

#include "domains/media/libs/audio/testing/signal.h"

namespace magpie {
namespace {

using audio::testing::LargestStep;
using audio::testing::Peak;

constexpr float kRate = 48000.0f;

class EffectsTest : public ::testing::Test {
 protected:
  EffectsTest() { effects.Prepare(kRate); }

  // The left side of what becomes of `in`, on both.
  std::vector<float> Process(const EffectSettings& settings, std::vector<float> in) {
    std::vector<float> right = in;
    for (size_t i = 0; i < in.size(); i += Effects::kMost)
      effects.Process(settings, &in[i], &right[i],
                      static_cast<int>(std::min<size_t>(Effects::kMost, in.size() - i)));
    return in;
  }
  static std::vector<float> Click(float seconds) {
    std::vector<float> in(static_cast<size_t>(seconds * kRate));
    in[0] = 1.0f;
    return in;
  }
  static std::vector<float> Hum(float seconds) {
    std::vector<float> in(static_cast<size_t>(seconds * kRate));
    for (size_t i = 0; i < in.size(); ++i)
      in[i] = 0.5f * std::sin(0.02f * static_cast<float>(i % 314159));
    return in;
  }

  Effects effects;
};

TEST_F(EffectsTest, OffTheyLeaveTheSoundAlone) {
  const auto in = Hum(0.5f);
  EXPECT_EQ(Process({}, in), in);
}

TEST_F(EffectsTest, TheEchoComesAfterItsTimeAndIsAddedToTheSound) {
  const auto out = Process({.echo = 0.5f, .echo_time_s = 0.1f, .echo_feedback = 0.5f}, Click(0.5f));
  EXPECT_EQ(out[0], 1.0f);
  EXPECT_NEAR(out[4800], 0.5f, 1e-3f);
  EXPECT_NEAR(out[9600], 0.25f, 1e-3f);
  EXPECT_LT(std::abs(out[2400]), 1e-4f);
}

TEST_F(EffectsTest, TheReverbHearsTheEcho) {
  EffectSettings settings{.reverb = 0.5f, .reverb_size_m = 5.0f, .reverb_decay_s = 0.3f};
  const auto late = [&] {
    effects.Reset();
    const auto out = Process(settings, Click(1.2f));
    return Peak({out.begin() + 49000, out.end()});
  };
  const float dry = late();
  settings.echo = 1.0f;
  settings.echo_time_s = 1.0f;
  settings.echo_feedback = 0.0f;
  EXPECT_GT(late(), 10.0f * dry + 0.001f);
}

TEST_F(EffectsTest, TurningThemUpAndDownDoesNotClick) {
  const auto hum = Hum(2.0f);
  std::vector<float> out;
  for (float level : {0.0f, 1.0f, 0.0f, 0.7f, 0.2f}) {
    const EffectSettings settings{.echo = level, .echo_time_s = 0.05f, .reverb = level};
    const auto part = Process(settings, {hum.begin() + static_cast<std::ptrdiff_t>(out.size()),
                                         hum.begin() + static_cast<std::ptrdiff_t>(out.size()) +
                                             Effects::kMost * 200 + 17});
    out.insert(out.end(), part.begin(), part.end());
  }
  EXPECT_LT(LargestStep(out), 4.0f * LargestStep(hum));
}

TEST_F(EffectsTest, OnceTurnedOffTheyForget) {
  EffectSettings settings{.echo = 1.0f, .echo_time_s = 0.3f, .reverb = 1.0f};
  Process(settings, Hum(0.5f));
  settings.echo = settings.reverb = 0.0f;
  Process(settings, std::vector<float>(9600));
  settings.echo = settings.reverb = 1.0f;
  EXPECT_EQ(Peak(Process(settings, std::vector<float>(48000))), 0.0f);
}

TEST_F(EffectsTest, AfterTheirTailLittleIsLeft) {
  for (const EffectSettings settings :
       {EffectSettings{.echo = 1.0f, .echo_time_s = 0.2f, .echo_feedback = 0.6f},
        EffectSettings{.reverb = 1.0f, .reverb_decay_s = 1.0f},
        EffectSettings{
            .echo = 1.0f, .echo_time_s = 0.2f, .reverb = 1.0f, .reverb_decay_s = 1.0f}}) {
    effects.Reset();
    Process(settings, Hum(1.0f));
    const auto tail = static_cast<size_t>(Effects::Tail(settings) * kRate);
    const auto out = Process(settings, std::vector<float>(tail + 9600));
    EXPECT_LT(Peak({out.end() - 9600, out.end()}), 3e-4f);
    EXPECT_GT(Peak({out.begin(), out.begin() + 9600}), 0.01f);
  }
}

TEST_F(EffectsTest, AnEffectThatIsOffHasNoTail) {
  EXPECT_LT(Effects::Tail({.echo_time_s = 4.0f, .reverb_decay_s = 30.0f}), 0.1);
}

}  // namespace
}  // namespace magpie
