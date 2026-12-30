#include "domains/media/libs/audio/dsp/effects.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace audio {
namespace {

constexpr float kFade = 0.1f;  // Seconds. Each mix is within 1% of gone in a fifth of it.

// Leaves a sound alone up to here, and bends the rest in under full scale.
float Soften(float in) {
  constexpr float kKnee = 0.7f, kRoom = 1.0f - kKnee;
  const float size = std::abs(in);
  return size <= kKnee ? in : std::copysign(kKnee + kRoom * std::tanh((size - kKnee) / kRoom), in);
}

}  // namespace

template <typename Effect>
int Effects::Stage<Effect>::Process(auto settings, float* left_side, float* right_side, int samples,
                                    bool fresh, float smoothing, int fade) {
  const bool on = !settings.bypassed;
  if (left == 0 || fresh) {
    if (!on) return 0;
    effect.Reset();
    in.Snap(fresh ? 1.0f : 0.0f);
    mix.Snap(fresh ? settings.mix : 0.0f);
  }
  const int all = on ? samples : std::min(left, samples);
  left = on ? fade : left - all;
  const float to = on ? settings.mix : 0.0f;
  settings.mix = 1.0f;
  settings.bypassed = false;
  std::array<std::array<float, 64>, 2> wet;
  for (int at = 0; at < all; at += static_cast<int>(wet[0].size())) {
    const auto some = static_cast<size_t>(std::min(all - at, static_cast<int>(wet[0].size())));
    for (size_t i = 0; i < some; ++i) {
      const float gain = in.Next(1.0f, smoothing);
      wet[0][i] = gain * left_side[static_cast<size_t>(at) + i];
      if (right_side != nullptr) wet[1][i] = gain * right_side[static_cast<size_t>(at) + i];
    }
    effect.Process(settings, wet[0].data(), right_side == nullptr ? nullptr : wet[1].data(),
                   static_cast<int>(some));
    for (size_t i = 0; i < some; ++i) {
      const float share = mix.Next(to, smoothing);
      const auto blend = [&](float& dry, float with) { dry = (1.0f - share) * dry + share * with; };
      blend(left_side[static_cast<size_t>(at) + i], wet[0][i]);
      if (right_side != nullptr) blend(right_side[static_cast<size_t>(at) + i], wet[1][i]);
    }
  }
  return all;
}

void Effects::Prepare(float sample_rate) {
  delay_.effect.Prepare(sample_rate);
  reverb_.effect.Prepare(sample_rate);
  rate_ = sample_rate;
  smoothing_ = Approach(0.02f, 0.01f, sample_rate);
  fade_ = static_cast<int>(kFade * sample_rate);
  Reset();
}

void Effects::Reset() {
  delay_.left = reverb_.left = 0;
  fresh_ = true;
}

void Effects::Process(const EffectsSettings& settings, float* left, float* right, int samples) {
  if (samples == 0) return;
  const bool on = !settings.delay.bypassed || !settings.reverb.bypassed;
  if (delay_.left == 0 && reverb_.left == 0) ceiling_.Snap(0.0f);
  // Not as two arguments, which a compiler may run in either order.
  int played = delay_.Process(settings.delay, left, right, samples, fresh_, smoothing_, fade_);
  played = std::max(
      played, reverb_.Process(settings.reverb, left, right, samples, fresh_, smoothing_, fade_));
  fresh_ = false;
  for (int i = 0; i < played; ++i) {
    const float ceiling = ceiling_.Next(on ? 1.0f : 0.0f, smoothing_);
    for (float* side : {left, right})
      if (side != nullptr)
        side[i] = std::clamp(side[i] + ceiling * (Soften(side[i]) - side[i]), -1.0f, 1.0f);
  }
}

}  // namespace audio
