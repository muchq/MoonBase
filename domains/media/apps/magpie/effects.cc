#include "domains/media/apps/magpie/effects.h"

#include <algorithm>
#include <cmath>

namespace magpie {
namespace {

constexpr float kSmoothing = 0.02f;  // Seconds to within 1%.

// Each is all effect. How much of it is heard is Effects' own business.
audio::DelaySettings EchoOf(const EffectSettings& settings) {
  return {.time_s = settings.echo_time_s, .feedback = settings.echo_feedback, .mix = 1.0f};
}
audio::ReverbSettings ReverbOf(const EffectSettings& settings) {
  return {.size_m = settings.reverb_size_m, .decay_s = settings.reverb_decay_s, .mix = 1.0f};
}

double TailOf(const EffectSettings& settings, double echo) {
  // Long enough for a level that has just been turned down to get there.
  return 2.0 * kSmoothing + (settings.echo > 0.0f ? echo : 0.0) +
         (settings.reverb > 0.0f ? audio::Reverb::Tail(ReverbOf(settings)) : 0.0);
}

}  // namespace

double Effects::Tail(const EffectSettings& settings) {
  return TailOf(settings, audio::Delay::Tail(EchoOf(settings)));
}

double Effects::TailNow(const EffectSettings& settings) const {
  return TailOf(settings, audio::Delay::TailAfterAChange(EchoOf(settings), echo_.behind_s()));
}

void Effects::Prepare(float sample_rate) {
  smoothing_ = audio::Approach(kSmoothing, 0.01f, sample_rate);
  echo_.Prepare(sample_rate);
  reverb_.Prepare(sample_rate);
  Reset();
}

void Effects::Reset() {
  echo_.Reset();
  reverb_.Reset();
  fresh_ = true;
}

template <typename Effect, typename Settings>
void Effects::Add(Effect& effect, const Settings& settings, float to, audio::Smoothed& level,
                  float* left, float* right, int samples) {
  if (to == 0.0f && level.value() == 0.0f) return;
  Buffer wet_left, wet_right;
  std::copy_n(left, samples, wet_left.begin());
  std::copy_n(right, samples, wet_right.begin());
  effect.Process(settings, wet_left.data(), wet_right.data(), samples);
  for (int i = 0; i < samples; ++i) {
    const float now = level.Next(to, smoothing_);
    left[i] += now * wet_left[static_cast<size_t>(i)];
    right[i] += now * wet_right[static_cast<size_t>(i)];
  }
  // Too quiet to hear it stop. Turned up again, it starts with nothing in it.
  if (to == 0.0f && level.value() < 1e-5f) {
    level.Snap(0.0f);
    effect.Reset();
  }
}

void Effects::Process(const EffectSettings& settings, float* left, float* right, int samples) {
  if (fresh_) {
    echo_level_.Snap(settings.echo);
    reverb_level_.Snap(settings.reverb);
    fresh_ = false;
  }
  Add(echo_, EchoOf(settings), settings.echo, echo_level_, left, right, samples);
  Add(reverb_, ReverbOf(settings), settings.reverb, reverb_level_, left, right, samples);
}

}  // namespace magpie
