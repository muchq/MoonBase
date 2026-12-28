#include "domains/media/apps/trucks/synth.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace trucks {
namespace {

using audio::Approach;

constexpr float kRoot = 60.0f;  // The key that plays everything where its knob stands.
constexpr float kHeadroom = 0.5f;
constexpr float kDropCurve = 0.6f;
constexpr float kChoked = 0.008f;  // How long a hit takes to stop.
constexpr float kFaint = 1e-4f;    // Where one has rung out.
constexpr float kFaintAfter = 0.02f;

constexpr std::array<float Depths::*, kLayers> kLevelDepths{
    &Depths::noise_level, &Depths::metal_level, &Depths::boom_level};
constexpr std::array<float Depths::*, kFiltered> kCutoffDepths{&Depths::noise_cutoff_octaves,
                                                               &Depths::metal_cutoff_octaves};
constexpr std::array<float Depths::*, kFiltered> kResonanceDepths{&Depths::noise_resonance,
                                                                  &Depths::metal_resonance};

bool Moved(const Patch& patch, float Depths::*depth) {
  return std::ranges::any_of(kSources,
                             [&](const Source& by) { return patch.*by.depths.*depth != 0.0f; });
}
// Twelve o'clock is as it comes.
float Gain(float level) { return 4.0f * level * level; }

Controls::Values Targets(const Patch& patch) {
  Controls::Values to{};
  to.level = patch.levels;
  for (size_t i = 0; i < kFiltered; ++i) {
    to.cutoff_log2[i] = std::log2(patch.filters[i].cutoff_hz);
    to.resonance[i] = patch.filters[i].resonance;
  }
  to.grain_log2 = std::log2(patch.grain_hz);
  to.colour = patch.colour;
  to.metal_semitones = patch.metal_semitones;
  to.boom_log2 = std::log2(patch.boom_hz);
  to.drop_semitones = patch.drop_semitones;
  to.shell_log2 = std::log2(patch.shell_hz);
  to.ring_log2 = std::log2(patch.ring_s);
  to.shell_mix = patch.shell_mix;
  to.drive_db = patch.drive_db;
  to.width = patch.width;
  to.gain = patch.level;
  to.tune = patch.tune_semitones;
  to.key_track = patch.key_track;
  to.velocity = patch.velocity;
  return to;
}

}  // namespace

bool Heard(const Patch& patch, size_t layer) {
  return patch.levels[layer] > 0.0f || Moved(patch, kLevelDepths[layer]);
}

float Length(const Patch& patch) {
  float longest = 0.0f;
  for (size_t i = 0; i < kLayers; ++i)
    if (Heard(patch, i)) longest = std::max(longest, Length(patch.contours[i]));
  const bool shell = patch.shell_mix > 0.0f || Moved(patch, &Depths::shell_mix);
  return longest + (shell && longest > 0.0f ? patch.ring_s : 0.0f);
}

void Controls::Snap(const Patch& patch) {
  now = Targets(patch);
  depths.Snap(patch);
}

void Controls::Follow(const Patch& patch, float coefficient) {
  using Flat = std::array<float, sizeof(Values) / sizeof(float)>;
  const auto to = std::bit_cast<Flat>(Targets(patch));
  auto at = std::bit_cast<Flat>(now);
  for (size_t i = 0; i < at.size(); ++i) at[i] += coefficient * (to[i] - at[i]);
  now = std::bit_cast<Values>(at);
  depths.Follow(patch, coefficient);
}

void Voice::Start(int note, float velocity, float, float) {
  if (idle()) fresh_ = true;
  note_ = note;
  velocity_ = velocity;
  held_ = sounding_ = struck_ = true;
}

void Voice::Release() { held_ = false; }

void Voice::Silence() { held_ = sounding_ = false; }

void Voice::Strike(const Patch& patch, Random& random) {
  if (fresh_) {
    for (Burst& burst : bursts_) burst.Reset();
    spare_.Reset();
    grains_.Reset();
    cluster_.Scatter(random);
    phase_ = 0.0;
    sides_ = {};
    wide_ = false;
    open_ = 1.0f;
  }
  for (size_t i = 0; i < kLayers; ++i)
    if (Heard(patch, i)) bursts_[i].Strike(patch.contours[i]);
  spare_.Strike(patch.spare);
  metal_ = patch.metal;
  material_ = patch.material;
  choke_ = patch.choke;
  seconds_ = loud_ = 0.0f;
  struck_ = fresh_ = false;
}

Frame Voice::Next(const Patch& patch, const Controls& controls, float lfo, float bend_semitones,
                  float sample_rate, float smoothing, Random& random) {
  if (struck_) Strike(patch, random);
  const Levels levels{spare_.Next(sample_rate), lfo, velocity_};
  const auto moved = [&](float Depths::*depth) { return controls.depths.Of(depth, levels); };
  const auto share = [&](float knob, float Depths::*depth) {
    return std::clamp(knob + moved(depth), 0.0f, 1.0f);
  };
  const Controls::Values& now = controls.now;
  const float faster = (now.tune + moved(&Depths::tune_semitones) + bend_semitones +
                        now.key_track * (static_cast<float>(note_) - kRoot)) /
                       12.0f;  // In octaves.

  // Read before the envelopes move on.
  const float since = bursts_[kBoom].seconds();
  const float drop = bursts_[kBoom].strength() * now.drop_semitones / 12.0f;
  std::array<float, kLayers> loud{};
  for (size_t i = 0; i < kLayers; ++i)
    loud[i] = bursts_[i].Next(sample_rate) * Gain(share(now.level[i], kLevelDepths[i]));

  const float turn = share(now.width, &Depths::width) * std::numbers::pi_v<float> / 4.0f;
  const bool wide = wide_ || turn > 1e-5f;
  if (wide && !wide_) sides_[1] = sides_[0];  // From here each has a past of its own.
  wide_ = wide;

  std::array<Wide, kFiltered> sources;
  if (loud[kNoise] > 0.0f)
    sources[kNoise] =
        grains_.Next(std::min(std::exp2(now.grain_log2 + moved(&Depths::grain_octaves)), kSolid),
                     now.colour + moved(&Depths::colour), sample_rate, random);
  if (loud[kMetal] > 0.0f)
    sources[kMetal] = cluster_.Next(
        metal_, std::exp2(faster + (now.metal_semitones + moved(&Depths::metal_semitones)) / 12.0f),
        sample_rate);
  float boom = 0.0f;
  if (loud[kBoom] > 0.0f) {
    const float hz = std::exp2(now.boom_log2 + moved(&Depths::boom_octaves) + faster +
                               drop * Fall(since / patch.drop_s, kDropCurve));
    phase_ += static_cast<double>(std::min(hz / sample_rate, 0.45f));
    phase_ -= std::floor(phase_);
    boom = loud[kBoom] * std::sin(2.0f * std::numbers::pi_v<float> * static_cast<float>(phase_));
  }

  std::array<audio::FilterSettings, kFiltered> filters = patch.filters;
  for (size_t i = 0; i < kFiltered; ++i) {
    filters[i].cutoff_hz = std::clamp(
        std::exp2(now.cutoff_log2[i] + moved(kCutoffDepths[i]) + faster), 20.0f, 20000.0f);
    filters[i].resonance = share(now.resonance[i], kResonanceDepths[i]);
  }
  const float mix = share(now.shell_mix, &Depths::shell_mix);
  const float shell_hz = std::exp2(now.shell_log2 + moved(&Depths::shell_octaves) + faster);
  const float ring_s = std::min(std::exp2(now.ring_log2 + moved(&Depths::ring_octaves)), 20.0f);
  const float drive = std::clamp(now.drive_db + moved(&Depths::drive_db), 0.0f, kDeepestDrive);
  const float push = std::pow(10.0f, drive / 20.0f);

  std::array<float, 2> out{};
  for (size_t s = 0; s < (wide ? 2 : 1); ++s) {
    Side& side = sides_[s];
    const float middle = std::cos(turn), apart = s == 0 ? std::sin(turn) : -std::sin(turn);
    float sum = boom;
    for (size_t i = 0; i < kFiltered; ++i) {
      if (!Heard(patch, i) && loud[i] == 0.0f) continue;
      // Shaped first, so that a grain near the end still rings the filter.
      const float shaped = loud[i] * (middle * sources[i].middle + apart * sources[i].side);
      sum += side.filters[i].Process(shaped, filters[i], sample_rate, smoothing);
    }
    if (mix > 0.0f)
      sum = std::lerp(sum, side.shell.Next(sum, material_, shell_hz, ring_s, sample_rate), mix);
    // The first few dB fade it in.
    if (drive > 0.0f)
      sum = std::lerp(sum, side.drive.Next(push * sum), std::min(drive / 3.0f, 1.0f));
    out[s] = sum;
  }
  if (!wide) out[1] = out[0];

  const float step = 1.0f / (kChoked * sample_rate);
  open_ = std::clamp(open_ + (choke_ && !held_ ? -step : step), 0.0f, 1.0f);
  loud_ = std::max(std::max(std::abs(out[0]), std::abs(out[1])),
                   loud_ * (1.0f - Approach(kFaintAfter, 0.01f, sample_rate)));
  const bool struck_out = std::ranges::all_of(bursts_, &Burst::idle);
  if (open_ == 0.0f || (struck_out && loud_ < kFaint)) Silence();
  seconds_ += 1.0f / sample_rate;

  const float gain = open_ * (1.0f - now.velocity * (1.0f - velocity_)) *
                     std::min(now.gain * std::pow(10.0f, moved(&Depths::level_db) / 20.0f), 1.0f);
  return {gain * out[0], gain * out[1]};
}

void Synth::Prepare(float sample_rate) {
  sample_rate_ = sample_rate;
  smoothing_ = Approach(0.02f, 0.01f, sample_rate);
  Silence();
}

void Synth::NoteOn(int note, float velocity) {
  voices_.NoteOn(note, velocity);
  struck_ = true;
}

void Synth::Silence() {
  voices_.Silence();
  random_ = {};
  quiet_ = true;
}

Frame Synth::Next(const Patch& patch) {
  const Swing& swing = patch.swing;
  if (struck_ && swing.run != audio::LfoRun::kFree) lfo_.Restart();
  struck_ = false;
  float lfo = lfo_.Next(swing.shape, swing.hz, sample_rate_, smoothing_, swing.run);
  if (sounding() == 0) {
    quiet_ = true;
    return {};
  }
  if (quiet_) {  // Nobody hears a knob jump.
    controls_.Snap(patch);
    lfo = lfo_.Settle(swing.shape, sample_rate_, smoothing_, swing.run);
    quiet_ = false;
  } else {
    controls_.Follow(patch, smoothing_);
  }
  Frame mix;
  voices_.Each([&](Voice& voice) {
    const Frame out =
        voice.Next(patch, controls_, lfo, bend_semitones_, sample_rate_, smoothing_, random_);
    mix.left += out.left;
    mix.right += out.right;
  });
  return {std::tanh(kHeadroom * mix.left), std::tanh(kHeadroom * mix.right)};
}

}  // namespace trucks
