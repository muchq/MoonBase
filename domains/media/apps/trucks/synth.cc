#include "domains/media/apps/trucks/synth.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace trucks {
namespace {

using audio::Approach;

constexpr float kMovesHz = 3000.0f;  // How often the sources move the controls.
constexpr float kRoot = 60.0f;       // The key that plays everything where its knob stands.
constexpr float kWheel = 2.0f;       // How far the pitch wheel goes, in semitones.
constexpr float kHeadroom = 0.5f;
constexpr float kDropCurve = 0.6f;
constexpr float kChoked = 0.008f;  // How long a hit takes to stop.
constexpr float kLongestRing = 20.0f;
constexpr float kBuildsUpDb = 45.0f;
// How long a knob takes to get 120 dB closer to where it is put. What it was doing may have
// been that much louder than what is left.
constexpr float kSettles = 0.06f;
constexpr float kFaint = 1e-4f;  // Where one has rung out.
constexpr float kNothing = 1e-6f;
constexpr float kFaintAfter = 0.02f;
constexpr float kGetsGoing = 3.0f;  // How many cycles a steep filter may take to be heard.

constexpr std::array<float Depths::*, kLayers> kLevelDepths{
    &Depths::noise_level, &Depths::metal_level, &Depths::boom_level};
constexpr std::array<float Depths::*, kLayers> kDecayDepths{
    &Depths::noise_decay_octaves, &Depths::metal_decay_octaves, &Depths::boom_decay_octaves};
constexpr std::array<float Depths::*, kFiltered> kCutoffDepths{&Depths::noise_cutoff_octaves,
                                                               &Depths::metal_cutoff_octaves};
constexpr std::array<float Depths::*, kFiltered> kResonanceDepths{&Depths::noise_resonance,
                                                                  &Depths::metal_resonance};

bool Moved(const Patch& patch, float Depths::*depth) {
  return std::ranges::any_of(kSources,
                             [&](const Source& by) { return patch.*by.depths.*depth != 0.0f; });
}
// How far up the sources can take a control, or down if `way` is -1.
float Reach(const Patch& patch, float Depths::*depth, float way = 1.0f) {
  return std::max(way * patch.by_envelope.*depth, 0.0f) +
         std::max(way * patch.by_velocity.*depth, 0.0f) + std::abs(patch.by_lfo.*depth);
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

using Flat = std::array<float, sizeof(Moves) / sizeof(float)>;

// Of each of `samples` steps from one to the other.
Moves Glide(const Moves& from, const Moves& to, float samples) {
  const auto start = std::bit_cast<Flat>(from);
  auto step = std::bit_cast<Flat>(to);
  for (size_t i = 0; i < step.size(); ++i) step[i] = (step[i] - start[i]) / samples;
  return std::bit_cast<Moves>(step);
}

void Add(Moves& now, const Moves& step) {
  auto sum = std::bit_cast<Flat>(now);
  const auto more = std::bit_cast<Flat>(step);
  for (size_t i = 0; i < sum.size(); ++i) sum[i] += more[i];
  now = std::bit_cast<Moves>(sum);
}

// Whether any of the shell might be heard.
bool Rings(const Patch& patch) {
  return patch.shell_mix > 0.0f || Moved(patch, &Depths::shell_mix);
}

// How long the shell and the filters of the `heard` layers take to die away after a hit on
// `note`, at the most.
float Ringing(const Patch& patch, int note, const std::array<bool, kLayers>& heard) {
  const float lower = Reach(patch, &Depths::tune_semitones, -1.0f) + kWheel - patch.tune_semitones -
                      patch.key_track * (static_cast<float>(note) - kRoot);
  float ring = 0.0f;
  for (size_t i = 0; i < kFiltered; ++i) {
    if (!heard[i]) continue;
    const auto& [type, slope, cutoff_hz, resonance] = patch.filters[i];
    const float peak = std::min(resonance + Reach(patch, kResonanceDepths[i]), 1.0f);
    const float octaves = Reach(patch, kCutoffDepths[i], -1.0f) + lower / 12.0f;
    const float lowest = std::clamp(cutoff_hz * std::exp2(-octaves), 20.0f, 20000.0f);
    ring = std::max(ring, 2.2f / ((2.0f - 1.9f * peak) * lowest));
  }
  if (Rings(patch))
    ring += std::min(patch.ring_s * std::exp2(Reach(patch, &Depths::ring_octaves)), kLongestRing);
  // Drive brings up what is quiet, as does a boom at the shell's pitch, which builds up in it.
  float over_db = std::min(patch.drive_db + Reach(patch, &Depths::drive_db), kDeepestDrive);
  if (heard[kBoom] && Rings(patch)) over_db += kBuildsUpDb;
  return ring * (1.0f + over_db / 60.0f);
}

}  // namespace

bool Heard(const Patch& patch, size_t layer) {
  return patch.levels[layer] > 0.0f || Moved(patch, kLevelDepths[layer]);
}

float Length(const Patch& patch) {
  float longest = 0.0f;
  std::array<bool, kLayers> heard{};
  for (size_t i = 0; i < kLayers; ++i) {
    heard[i] = Heard(patch, i);
    if (!heard[i]) continue;
    Contour contour = patch.contours[i];
    contour.decay_s *= std::exp2(Reach(patch, kDecayDepths[i]));
    longest = std::max(longest, Length(contour));
  }
  return longest > 0.0f ? longest + Ringing(patch, 0, heard) : 0.0f;  // On the lowest key.
}

std::array<bool, kLayers> Voice::Sounding(const Patch& patch) const {
  std::array<bool, kLayers> sounding{};
  for (size_t i = 0; i < kFiltered; ++i) sounding[i] = Heard(patch, i) || filtered_[i] > kNothing;
  sounding[kBoom] = boomed_;
  return sounding;
}

float Voice::Remaining(const Patch& patch) const {
  if (idle()) return 0.0f;
  float longest = 0.0f;
  for (size_t i = 0; i < kLayers; ++i)
    longest = std::max(longest, bursts_[i].Remaining(std::exp2(Reach(patch, kDecayDepths[i]))));
  return kSettles + longest + Ringing(patch, note_, Sounding(patch));
}

float Synth::Remaining(const Patch& patch) {
  float longest = 0.0f;
  voices_.Each([&](const Voice& voice) { longest = std::max(longest, voice.Remaining(patch)); });
  return longest;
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

void Voice::Follow(const audio::Song& song, int length) {
  if (lfo_) lfo_->Follow(song, length, run_);
}

void Voice::Strike(const Patch& patch, audio::Lfo& lfo, Random& random) {
  run_ = patch.swing.run;
  lfo_.reset();
  if (run_ != audio::LfoRun::kFree) {
    lfo.Restart();
    lfo_ = lfo;
  }
  if (fresh_) {
    velocity_now_.Snap(velocity_);
    for (Burst& burst : bursts_) burst.Reset();
    spare_.Reset();
    grains_.Reset();
    cluster_.Scatter(random);
    phase_ = 0.0;
    sides_ = {};
    filtered_ = {};
    boomed_ = false;
    wide_ = false;
    open_ = 1.0f;
  }
  for (size_t i = 0; i < kLayers; ++i)
    if (Heard(patch, i)) bursts_[i].Strike(patch.contours[i]);
  boomed_ = boomed_ || Heard(patch, kBoom);
  spare_.Strike(patch.spare);
  metal_ = patch.metal;
  material_ = patch.material;
  choke_ = patch.choke;
  seconds_ = loud_ = since_ = 0.0f;
  struck_ = fresh_ = false;
}

Frame Voice::Next(const Patch& patch, const Controls& controls, audio::Lfo& lfo, float swing,
                  float bend_semitones, float sample_rate, float smoothing, Random& random,
                  int left, int every) {
  const bool struck = struck_, fresh = fresh_;
  if (struck) Strike(patch, lfo, random);
  if (lfo_) {
    const auto& [hz, shape, sync, run] = patch.swing;
    swing = lfo_->Next(shape, hz, sample_rate, smoothing, run_);
    if (struck) swing = lfo_->Settle(shape, sample_rate, smoothing, run_);
  }
  if (struck) behind_ = fresh ? 0.0f : swing_ - swing;
  behind_ -= smoothing * behind_;
  swing_ = swing + behind_;
  const Levels levels{spare_.Next(sample_rate), swing_, velocity_now_.Next(velocity_, smoothing)};

  if (left == every) now_ = to_;
  if (struck || left == every) {
    heard_ = Sounding(patch);
    rings_ = Rings(patch);
    to_ = Aim(controls, levels, bend_semitones, sample_rate);
    if (struck && fresh) now_ = to_;
    step_ = Glide(now_, to_, static_cast<float>(left));
    if (!wide_ && to_.apart > 1e-5f) {
      wide_ = true;
      sides_[1] = sides_[0];  // From here each has a past of its own.
    }
    lowest_ = 20000.0f;
    for (size_t i = 0; i < kFiltered; ++i)
      if (heard_[i])
        lowest_ =
            std::min(lowest_, std::atan(to_.pitch[i]) * sample_rate / std::numbers::pi_v<float>);
    fade_ = Approach(kFaintAfter, 0.01f, sample_rate);
  } else {
    Add(now_, step_);
  }
  const Moves& now = now_;

  // Read before the envelopes move on.
  const float since = bursts_[kBoom].seconds();
  const float drop = bursts_[kBoom].strength() * now.drop;
  std::array<float, kLayers> loud{};
  for (size_t i = 0; i < kLayers; ++i)
    loud[i] = bursts_[i].Next(sample_rate, now.stretch[i]) * now.gain[i];

  std::array<Wide, kFiltered> sources;
  if (loud[kNoise] > 0.0f)
    sources[kNoise] = grains_.Next(now.grain_hz, now.colour, sample_rate, random);
  if (loud[kMetal] > 0.0f) sources[kMetal] = cluster_.Next(metal_, now.metal_ratio, sample_rate);
  float boom = 0.0f;
  if (loud[kBoom] > 0.0f) {
    const float hz = std::exp2(now.boom_log2 + drop * Fall(since / patch.drop_s, kDropCurve));
    phase_ += static_cast<double>(std::min(hz / sample_rate, 0.45f));
    phase_ -= std::floor(phase_);
    boom = loud[kBoom] * std::sin(2.0f * std::numbers::pi_v<float> * static_cast<float>(phase_));
  }

  std::array<audio::FilterSettings, kFiltered> filters = patch.filters;
  std::array<bool, kFiltered> open{};
  for (size_t i = 0; i < kFiltered; ++i) {
    filters[i].resonance = now.resonance[i];
    // One that has died away under a long ring has nothing left to do.
    open[i] = !bursts_[i].idle() ||
              (heard_[i] && (filtered_[i] > kNothing || since_ * lowest_ <= kGetsGoing));
    filtered_[i] *= 1.0f - fade_;
  }
  std::array<float, 2> out{};
  float now_loud = 0.0f;
  for (size_t s = 0; s < (wide_ ? 2 : 1); ++s) {
    Side& side = sides_[s];
    const float apart = s == 0 ? now.apart : -now.apart;
    float sum = boom;
    for (size_t i = 0; i < kFiltered; ++i) {
      if (!open[i]) continue;
      // Shaped first, so that a grain near the end still rings the filter.
      const float shaped = loud[i] * (now.middle * sources[i].middle + apart * sources[i].side);
      const float filtered = side.filters[i].Process(
          shaped, filters[i], audio::Filter::Cutoff{now.pitch[i]}, smoothing);
      filtered_[i] = std::max(filtered_[i], std::abs(filtered));
      sum += filtered;
    }
    if (rings_ || now.mix > 0.0f) {
      const float shell = side.shell.Next(sum, material_, now.shell_hz, now.ring_s, sample_rate);
      now_loud = std::max(now_loud, std::abs(shell));  // It may yet come back into the mix.
      sum = std::lerp(sum, shell, now.mix);
    }
    if (now.driven > 0.0f) sum = std::lerp(sum, side.drive.Next(now.push * sum), now.driven);
    out[s] = sum;
    now_loud = std::max(now_loud, std::abs(sum));
  }
  if (!wide_) out[1] = out[0];

  const float step = 1.0f / (kChoked * sample_rate);
  open_ = std::clamp(open_ + (choke_ && !held_ ? -step : step), 0.0f, 1.0f);
  loud_ = std::max(now_loud, loud_ * (1.0f - fade_));
  if (std::ranges::all_of(bursts_, &Burst::idle)) since_ += 1.0f / sample_rate;
  if (open_ == 0.0f || (since_ * lowest_ > kGetsGoing && loud_ < kFaint)) Silence();
  seconds_ += 1.0f / sample_rate;

  const float gain = open_ * now.level;
  return {gain * out[0], gain * out[1]};
}

Moves Voice::Aim(const Controls& controls, const Levels& levels, float bend_semitones,
                 float sample_rate) const {
  const auto moved = [&](float Depths::*depth) { return controls.depths.Of(depth, levels); };
  const auto share = [&](float knob, float Depths::*depth) {
    return std::clamp(knob + moved(depth), 0.0f, 1.0f);
  };
  const Controls::Values& now = controls.now;
  const float faster = (now.tune + moved(&Depths::tune_semitones) + bend_semitones +
                        now.key_track * (static_cast<float>(note_) - kRoot)) /
                       12.0f;  // In octaves.
  Moves to{};
  for (size_t i = 0; i < kLayers; ++i) {
    to.gain[i] = Gain(share(now.level[i], kLevelDepths[i]));
    to.stretch[i] = std::exp2(moved(kDecayDepths[i]));
  }
  for (size_t i = 0; i < kFiltered; ++i) {
    const float hz = std::exp2(now.cutoff_log2[i] + moved(kCutoffDepths[i]) + faster);
    to.pitch[i] = audio::Poles::Pitch(std::clamp(hz, 20.0f, 20000.0f), sample_rate);
    to.resonance[i] = share(now.resonance[i], kResonanceDepths[i]);
  }
  to.grain_hz = std::min(std::exp2(now.grain_log2 + moved(&Depths::grain_octaves)), kSolid);
  to.colour = now.colour + moved(&Depths::colour);
  to.metal_ratio =
      std::exp2(faster + (now.metal_semitones + moved(&Depths::metal_semitones)) / 12.0f);
  to.boom_log2 = now.boom_log2 + moved(&Depths::boom_octaves) + faster;
  to.drop = (now.drop_semitones + moved(&Depths::drop_semitones)) / 12.0f;
  const float turn = share(now.width, &Depths::width) * std::numbers::pi_v<float> / 4.0f;
  to.middle = std::cos(turn);
  to.apart = std::sin(turn);
  to.mix = share(now.shell_mix, &Depths::shell_mix);
  to.shell_hz = std::exp2(now.shell_log2 + moved(&Depths::shell_octaves) + faster);
  to.ring_s = std::min(std::exp2(now.ring_log2 + moved(&Depths::ring_octaves)), kLongestRing);
  const float drive = std::clamp(now.drive_db + moved(&Depths::drive_db), 0.0f, kDeepestDrive);
  to.push = std::pow(10.0f, drive / 20.0f);
  to.driven = std::min(drive / 3.0f, 1.0f);  // The first few dB fade it in.
  to.level = (1.0f - now.velocity * (1.0f - velocity_now_.value())) *
             std::min(now.gain * std::pow(10.0f, moved(&Depths::level_db) / 20.0f), 1.0f);
  return to;
}

void Synth::Prepare(float sample_rate) {
  sample_rate_ = sample_rate;
  smoothing_ = Approach(0.02f, 0.01f, sample_rate);
  every_ = std::max(static_cast<int>(sample_rate / kMovesHz), 1);
  follow_ = Approach(0.02f, 0.01f, sample_rate / static_cast<float>(every_));
  Silence();
}

void Synth::NoteOn(int note, float velocity) { voices_.NoteOn(note, velocity); }

void Synth::Silence() {
  voices_.Silence();
  random_ = {};
  quiet_ = true;
}

Frame Synth::Next(const Patch& patch) {
  const Swing& swing = patch.swing;
  float lfo = lfo_.Next(swing.shape, swing.hz, sample_rate_, smoothing_, swing.run);
  if (sounding() == 0) {
    quiet_ = true;
    return {};
  }
  if (quiet_) {  // Nobody hears a knob jump.
    controls_.Snap(patch);
    lfo = lfo_.Settle(swing.shape, sample_rate_, smoothing_, swing.run);
    quiet_ = false;
    left_ = every_;
  } else if (--left_ == 0) {
    controls_.Follow(patch, follow_);
    left_ = every_;
  }
  Frame mix;
  voices_.Each([&](Voice& voice) {
    const Frame out = voice.Next(patch, controls_, lfo_, lfo, bend_semitones_, sample_rate_,
                                 smoothing_, random_, left_, every_);
    mix.left += out.left;
    mix.right += out.right;
  });
  return {std::tanh(kHeadroom * mix.left), std::tanh(kHeadroom * mix.right)};
}

}  // namespace trucks
