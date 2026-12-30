#include "domains/media/apps/polymoon/synth.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace polymoon {
namespace {

using audio::Approach;

// Leaves room for a chord: four notes together reach about full level.
constexpr float kHeadroom = 0.4f;
// Seconds for a dropped note to go, too few to hear it as part of the next.
constexpr float kFade = 0.002f;

audio::Envelope::Settings Settings(const Contour& contour) {
  return {contour.attack_s, contour.decay_s, contour.sustain, contour.release_s};
}

Controls::Values Targets(const Patch& patch) {
  return {.tune = patch.tune_semitones,
          .detune = patch.detune_cents,
          .width = patch.pulse_width,
          .first_level = patch.first_level,
          .interval = patch.interval_semitones,
          .second_level = patch.second_level,
          .noise_level = patch.noise_level,
          .cutoff_log2 = std::log2(patch.cutoff_hz),
          .resonance = patch.resonance,
          .key_track = patch.key_track,
          .drive_gain = std::pow(10.0f, patch.drive_db / 20.0f),
          .level = patch.level,
          .spread = patch.spread,
          .stereo = patch.stereo,
          .velocity = patch.velocity};
}

}  // namespace

void Controls::Snap(const Patch& patch) {
  now = Targets(patch);
  depths.Snap(patch);
}

void Controls::Follow(const Patch& patch, float coefficient) {
  const Values to = Targets(patch);
  for (float Values::*value :
       {&Values::tune, &Values::detune, &Values::width, &Values::first_level, &Values::interval,
        &Values::second_level, &Values::noise_level, &Values::cutoff_log2, &Values::resonance,
        &Values::key_track, &Values::drive_gain, &Values::level, &Values::spread, &Values::stereo,
        &Values::velocity})
    now.*value += coefficient * (to.*value - now.*value);
  depths.Follow(patch, coefficient);
}

void Voice::Start(int note, float velocity, float from, float place) {
  if (loudness_.idle()) {
    first_.Reset();
    second_.Reset(true);
    // The same each time a key is struck, and another for each key of a chord.
    noise_ = audio::Random(static_cast<std::uint32_t>(note));
    first_filter_.Reset();
    second_filter_.Reset();
    drive_.Reset();
    second_envelope_.Reset();
    struck_.Snap(velocity);
    moving_.Snap(place);
  }
  note_ = note;
  held_ = true;
  glide_ = from - static_cast<float>(note);
  velocity_ = velocity;
  place_ = place;
  loudness_.Gate(true);
  second_envelope_.Gate(true);
}

void Voice::Release() {
  held_ = false;
  loudness_.Gate(false);
  second_envelope_.Gate(false);
}

void Voice::Silence() {
  held_ = false;
  loudness_.Reset();
  last_ = {};
  fading_ = 0.0f;
}

void Voice::Drop() {
  const Frame last = last_;
  Silence();
  last_ = tail_ = last;
  fading_ = 1.0f;
}

Frame Voice::Next(const Patch& patch, const Controls& controls, const Shared& shared,
                  float sample_rate, float noise_gain, float smoothing) {
  const float loudness = loudness_.Next(Settings(patch.loudness), sample_rate);
  const float struck = struck_.Next(velocity_, smoothing);
  // In the order of kSources.
  const std::array levels{shared.lfo, loudness,
                          second_envelope_.Next(Settings(patch.second), sample_rate), struck,
                          shared.wheel};
  const auto moved = [&](float Depths::*depth) { return controls.depths.Of(depth, levels); };
  const auto share = [&](float knob, float Depths::*depth) {
    return std::clamp(knob + moved(depth), 0.0f, 1.0f);
  };
  const Controls::Values& now = controls.now;

  glide_ -= Approach(patch.glide_s, 0.01f, sample_rate) * glide_;
  const float note = static_cast<float>(note_) + glide_ + shared.bend_semitones + now.tune +
                     moved(&Depths::tune_semitones);
  const auto increment = [&](float pitch) {
    return std::min(440.0f * std::exp2((pitch - 69.0f) / 12.0f) / sample_rate, 0.5f);
  };
  const float width = std::clamp(now.width + moved(&Depths::pulse_width), 0.5f, 0.95f);
  const float interval = now.interval + moved(&Depths::interval_semitones);
  // The knob is where middle C's cutoff stands.
  const float cutoff = std::exp2(now.cutoff_log2 + now.key_track * (note - 60.0f) / 12.0f +
                                 moved(&Depths::cutoff_octaves));
  // Filter holds both to its own range.
  const audio::FilterSettings settings{.type = patch.filter_type,
                                       .slope = patch.filter_slope,
                                       .cutoff_hz = std::min(cutoff, 20000.0f),
                                       .resonance = now.resonance + moved(&Depths::resonance)};
  const auto filtered = [&](audio::Filter& filter, float in) {
    return filter.Process(in, settings, sample_rate, smoothing);
  };
  const auto play = [&](audio::Unison& oscillator, Wave wave, float pitch) {
    return oscillator.Next(wave, increment(pitch), width, patch.unison, now.detune, smoothing);
  };
  // Each side has noise of its own, so that Stereo widens it. The two are as loud as one.
  const float noise_level =
      share(now.noise_level, &Depths::noise_level) / std::numbers::sqrt2_v<float>;
  const auto noise = [&] { return noise_level * noise_gain * noise_.Signed(); };
  const float first = filtered(
      first_filter_,
      share(now.first_level, &Depths::first_level) * play(first_, patch.wave, note) + noise());
  const float second =
      filtered(second_filter_, share(now.second_level, &Depths::second_level) *
                                       play(second_, patch.second_wave, note + interval) +
                                   noise());

  const float softened = 1.0f - now.velocity * (1.0f - struck);
  const float gain =
      std::min(now.level * softened * std::pow(10.0f, moved(&Depths::level_db) / 20.0f), 1.0f);
  const float apart = std::clamp(now.stereo + moved(&Depths::stereo), -1.0f, 1.0f);
  // The note's own place, with an oscillator to either side of it.
  const float side = moving_.Next(place_, smoothing) *
                     std::clamp(now.spread + moved(&Depths::spread), -1.0f, 1.0f);
  const Frame a = audio::Pan(1.0f, side - apart);
  const Frame b = audio::Pan(1.0f, side + apart);
  // How much the two are heard on the same side.
  const float together = (a.left * b.left + a.right * b.right) / 2.0f;
  // This also bounds the resonant peak, which can reach 20 dB.
  const auto [low, high] = drive_.Next({first, second}, together, now.drive_gain, sample_rate);
  const float loud = loudness * gain;
  last_ = {(low * a.left + high * b.left) * loud, (low * a.right + high * b.right) * loud};
  if (fading_ > 0.0f) {
    last_.left += fading_ * tail_.left;
    last_.right += fading_ * tail_.right;
    fading_ = std::max(fading_ - 1.0f / (kFade * sample_rate), 0.0f);
  }
  return last_;
}

void Synth::Prepare(float sample_rate) {
  sample_rate_ = sample_rate;
  noise_gain_ = audio::WhiteGain(sample_rate);
  smoothing_ = Approach(0.02f, 0.01f, sample_rate);
  Silence();
}

void Synth::Silence() {
  voices_.Silence();
  quiet_ = true;
}

Frame Synth::Next(const Patch& patch) {
  float lfo = lfo_.Next(patch.lfo_shape, patch.lfo_hz, sample_rate_, smoothing_);
  if (sounding() == 0) {
    quiet_ = true;
    return {};
  }
  if (quiet_) {  // Nobody hears a knob jump.
    controls_.Snap(patch);
    lfo = lfo_.Settle(patch.lfo_shape, sample_rate_, smoothing_);
    wheel_now_.Snap(wheel_);
    quiet_ = false;
  } else {
    controls_.Follow(patch, smoothing_);
  }
  const Shared shared{
      .lfo = lfo, .wheel = wheel_now_.Next(wheel_, smoothing_), .bend_semitones = bend_semitones_};
  Frame mix;
  voices_.Each([&](Voice& voice) {
    const Frame out = voice.Next(patch, controls_, shared, sample_rate_, noise_gain_, smoothing_);
    mix.left += out.left;
    mix.right += out.right;
  });
  return {std::tanh(kHeadroom * mix.left), std::tanh(kHeadroom * mix.right)};
}

}  // namespace polymoon
