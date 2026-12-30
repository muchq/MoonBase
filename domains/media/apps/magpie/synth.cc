#include "domains/media/apps/magpie/synth.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace magpie {
namespace {

using audio::Approach;

// Leaves room for a chord: four loud notes together reach about full level.
constexpr float kHeadroom = 0.5f;
// Seconds for a note cut short to go, too few to hear it as part of the next.
constexpr float kFade = 0.002f;
constexpr float kLoopFade = 0.03f;      // Seconds of the recording, at most.
constexpr double kShortestLoop = 32.0;  // Samples.
constexpr float kUndriven = 1e-5f;      // Of it in the mix: too little to hear it go.
constexpr float kFullyDrivenDb = 6.0f;  // Less than this mixes with the clean sound.

// Leaves a sound alone up to half of full scale, and holds the rest under it.
float Contain(float in) {
  const float over = std::abs(in) - 0.5f;
  return over <= 0.0f ? in : std::copysign(0.5f + 0.5f * std::tanh(2.0f * over), in);
}

}  // namespace

Stretch::Stretch(const Patch& patch, const Recording& recording) {
  const auto size = static_cast<double>(recording.size());
  start = static_cast<double>(patch.start) * size;
  end = std::max(static_cast<double>(patch.end) * size, std::min(start + kShortestLoop, size));
  loops = patch.loop && size > kShortestLoop;
  loop_start = std::clamp(static_cast<double>(patch.loop_start) * size, 0.0,
                          std::max(end - kShortestLoop, 0.0));
  fade = std::min(
      {static_cast<double>(kLoopFade * recording.rate()), (end - loop_start) / 2.0, loop_start});
}

Controls::Values Controls::Targets(const Patch& patch) {
  return {.tune = patch.tune_semitones,
          .cutoff_log2 = std::log2(patch.cutoff_hz),
          .resonance = patch.resonance,
          .drive_gain = std::pow(10.0f, patch.drive_db / 20.0f),
          .driven = std::min(patch.drive_db / kFullyDrivenDb, 1.0f),
          .level = patch.level,
          .velocity = patch.velocity};
}

void Controls::Snap(const Patch& patch, const Values& to) {
  now = to;
  depths.Snap(patch);
}

void Controls::Follow(const Patch& patch, const Values& to, float coefficient) {
  for (float Values::*value :
       {&Values::tune, &Values::cutoff_log2, &Values::resonance, &Values::drive_gain,
        &Values::driven, &Values::level, &Values::velocity})
    now.*value += coefficient * (to.*value - now.*value);
  depths.Follow(patch, coefficient);
}

void Voice::Start(int note, float velocity, float, float) {
  for (auto& filter : filters_) filter.Reset();
  for (auto& drive : drives_) drive.Reset();
  note_ = note;
  held_ = true;
  fresh_ = true;
  jumps_ = false;
  seam_ = {};
  velocity_ = velocity;
  envelope_.Reset();
  envelope_.Gate(true);
}

void Voice::Release() {
  held_ = false;
  envelope_.Gate(false);
}

void Voice::Silence() {
  held_ = false;
  envelope_.Reset();
  last_ = {};
  tail_ = {};
}

void Voice::Drop() {
  held_ = false;
  envelope_.Reset();
  tail_.Start(last_);
}

Frame Voice::Fade::Under(Frame sound, float sample_rate) {
  if (left <= 0.0f) return sound;
  sound.left += left * from.left;
  sound.right += left * from.right;
  left = std::max(left - 1.0f / (kFade * sample_rate), 0.0f);
  return sound;
}

void Voice::Follow(const Stretch& from, const Stretch& to) {
  jumps_ = !fresh_ && !envelope_.idle() &&
           (from.Fading(position_) > 0.0f || to.Fading(position_) > 0.0f || position_ >= to.end);
}

Frame Voice::Read(const Shared& shared, double step) {
  const Stretch& stretch = shared.stretch;
  if (fresh_) position_ = stretch.start;
  fresh_ = false;
  if (position_ >= stretch.end) {
    if (stretch.loops) {
      const double length = stretch.end - stretch.loop_start;
      position_ = stretch.loop_start + std::fmod(position_ - stretch.loop_start, length);
    } else {
      Drop();
      return {};
    }
  }
  Frame frame = shared.recording.At(position_, step);
  if (const float share = stretch.Fading(position_); share > 0.0f) {
    const Frame next = shared.recording.At(position_ - (stretch.end - stretch.loop_start), step);
    frame.left += share * (next.left - frame.left);
    frame.right += share * (next.right - frame.right);
  }
  position_ += step;
  if (std::exchange(jumps_, false))
    seam_.Start({read_.left - frame.left, read_.right - frame.right});
  return read_ = seam_.Under(frame, shared.sample_rate);
}

Frame Voice::Next(const Patch& patch, const Controls& controls, const Shared& shared) {
  const auto play = [&](Frame sound) { return last_ = tail_.Under(sound, shared.sample_rate); };
  if (envelope_.idle()) return play({});
  const float loudness = envelope_.Next(patch.envelope, shared.sample_rate);
  // In the order of kSources.
  const std::array levels{loudness, velocity_, shared.wheel};
  const auto moved = [&](float Depths::*depth) { return controls.depths.Of(depth, levels); };
  const Controls::Values& now = controls.now;

  const float semitones = static_cast<float>(note_ - 60) + shared.bend_semitones + now.tune +
                          moved(&Depths::tune_semitones);
  const double step = static_cast<double>(std::exp2(semitones / 12.0f) * shared.recording.rate() /
                                          shared.sample_rate);
  const Frame read = Read(shared, step);
  if (envelope_.idle()) return play({});

  // Filter holds both to its own range.
  const float cutoff = std::exp2(now.cutoff_log2 + moved(&Depths::cutoff_octaves));
  const audio::FilterSettings settings{.type = patch.filter_type,
                                       .cutoff_hz = std::min(cutoff, 20000.0f),
                                       .resonance = now.resonance + moved(&Depths::resonance)};
  const auto pitch =
      audio::Filter::Cutoff{audio::Poles::Pitch(settings.cutoff_hz, shared.sample_rate)};
  const auto shape = [&](size_t side, float in) {
    const float clean = filters_[side].Process(in, settings, pitch, shared.smoothing);
    if (now.driven < kUndriven) {
      drives_[side].Reset();
      return clean;
    }
    const float driven = drives_[side].Next(clean, now.drive_gain, shared.sample_rate);
    return clean + now.driven * (driven - clean);
  };
  const float softened = 1.0f - now.velocity * (1.0f - velocity_);
  const float gain =
      loudness *
      std::min(now.level * softened * std::pow(10.0f, moved(&Depths::level_db) / 20.0f), 1.0f);
  return play({gain * shape(0, read.left), gain * shape(1, read.right)});
}

void Synth::Prepare(float sample_rate) {
  sample_rate_ = sample_rate;
  smoothing_ = Approach(0.02f, 0.01f, sample_rate);
  effects_.Prepare(sample_rate);
  Silence();
}

void Synth::Use(const Recording& recording) {
  if (&recording == recording_) return;
  recording_ = &recording;
  voices_.Each([](Voice& voice) { voice.Drop(); });
}

void Synth::Silence() {
  voices_.Silence();
  effects_.Reset();
  quiet_ = true;
  ringing_ = false;
}

Frame Synth::Mix(const Patch& patch, const Controls::Values& to) {
  if (voices_.sounding() == 0) {
    quiet_ = true;
    return {};
  }
  if (quiet_) {  // Nobody hears a knob jump.
    controls_.Snap(patch, to);
    wheel_now_.Snap(wheel_);
    quiet_ = false;
  } else {
    controls_.Follow(patch, to, smoothing_);
  }
  since_ = 0.0;
  ringing_ = true;
  const float wheel = wheel_now_.Next(wheel_, smoothing_);
  Frame mix;
  voices_.Each([&](Voice& voice) {
    const Frame out = voice.Next(patch, controls_,
                                 {.recording = *recording_,
                                  .stretch = stretch_,
                                  .wheel = wheel,
                                  .bend_semitones = bend_semitones_,
                                  .sample_rate = sample_rate_,
                                  .smoothing = smoothing_});
    mix.left += out.left;
    mix.right += out.right;
  });
  return {kHeadroom * mix.left, kHeadroom * mix.right};
}

void Synth::Render(const Patch& patch, float* left, float* right, int samples) {
  if (const Stretch stretch(patch, *recording_); stretch != stretch_) {
    voices_.Each([&](Voice& voice) { voice.Follow(stretch_, stretch); });
    stretch_ = stretch;
  }
  if (patch.effects != turned_) {
    turned_ = patch.effects;
    since_ = 0.0;
  }
  const Controls::Values to = Controls::Targets(patch);
  for (int done = 0; done < samples;) {
    const int count = std::min(samples - done, Effects::kMost);
    float* const l = left + done;
    float* const r = right + done;
    for (int i = 0; i < count; ++i) {
      const Frame frame = Mix(patch, to);
      l[i] = frame.left;
      r[i] = frame.right;
      since_ += 1.0;
    }
    done += count;
    if (!ringing_) continue;
    effects_.Process(patch.effects, l, r, count);
    for (int i = 0; i < count; ++i) {
      l[i] = Contain(l[i]);
      r[i] = Contain(r[i]);
    }
    if (since_ >
        Effects::Tail(patch.effects, effects_.behind_s()) * static_cast<double>(sample_rate_)) {
      effects_.Reset();
      ringing_ = false;
    }
  }
}

float Synth::place() const {
  const double position = voices_.newest().position();
  if (position < 0.0 || recording_->size() == 0) return -1.0f;
  return std::min(static_cast<float>(position / static_cast<double>(recording_->size())), 1.0f);
}

}  // namespace magpie
