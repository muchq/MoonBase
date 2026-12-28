#include "domains/media/apps/polymoon/synth.h"

#include <algorithm>
#include <cmath>
#include <tuple>

namespace polymoon {
namespace {

using audio::Approach;

// Leaves room for a chord: four notes together reach about full level.
constexpr float kHeadroom = 0.4f;

// Where full spread puts notes: each new one takes the first place that no held note
// has. So a melody stays in the middle, whatever still rings, and a chord fans out.
constexpr std::array<float, Synth::kVoices> kPlaces{0.0f, -0.5f,  0.5f,  -1.0f,
                                                    1.0f, -0.75f, 0.75f, -0.25f};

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
        &Values::second_level, &Values::cutoff_log2, &Values::resonance, &Values::key_track,
        &Values::drive_gain, &Values::level, &Values::spread, &Values::stereo, &Values::velocity})
    now.*value += coefficient * (to.*value - now.*value);
  depths.Follow(patch, coefficient);
}

void Voice::Start(int note, float velocity, float from, float place) {
  if (idle()) {
    first_.Reset();
    second_.Reset(true);
    first_filter_.Reset();
    second_filter_.Reset();
    drive_.Reset();
    second_envelope_.Reset();
    gain_.Snap(velocity);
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
}

Frame Voice::Next(const Patch& patch, const Controls& controls, float lfo, float bend_semitones,
                  float sample_rate, float smoothing) {
  const float loudness = loudness_.Next(Settings(patch.loudness), sample_rate);
  // In the order of kSources.
  const std::array levels{lfo, loudness,
                          second_envelope_.Next(Settings(patch.second), sample_rate)};
  const auto moved = [&](float Depths::*depth) { return controls.depths.Of(depth, levels); };
  const auto share = [&](float knob, float Depths::*depth) {
    return std::clamp(knob + moved(depth), 0.0f, 1.0f);
  };
  const Controls::Values& now = controls.now;

  glide_ -= Approach(patch.glide_s, 0.01f, sample_rate) * glide_;
  const float note = static_cast<float>(note_) + glide_ + bend_semitones + now.tune +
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
  const float first = filtered(
      first_filter_, share(now.first_level, &Depths::first_level) * play(first_, patch.wave, note));
  const float second =
      filtered(second_filter_, share(now.second_level, &Depths::second_level) *
                                   play(second_, patch.second_wave, note + interval));

  const float softened = 1.0f - now.velocity * (1.0f - gain_.Next(velocity_, smoothing));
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
  return {(low * a.left + high * b.left) * loud, (low * a.right + high * b.right) * loud};
}

void Synth::Prepare(float sample_rate) {
  sample_rate_ = sample_rate;
  smoothing_ = Approach(0.02f, 0.01f, sample_rate);
  Silence();
}

void Synth::NoteOn(int note, float velocity) {
  // Its own voice first, then a free one, a released one, and a held one.
  const auto order = [&](const Slot& slot) {
    const Voice& voice = slot.voice;
    const int rank = voice.idle() ? 1 : voice.note() == note ? 0 : voice.held() ? 3 : 2;
    return std::tuple(rank, rank == 1 ? 0 : slot.since);
  };
  Slot& slot = *std::ranges::min_element(slots_, {}, order);
  std::array<bool, kVoices> taken{};
  for (const Slot& other : slots_)
    if (&other != &slot && other.voice.held()) taken[other.place] = true;
  slot.place = static_cast<size_t>(std::ranges::find(taken, false) - taken.begin());
  slot.voice.Start(note, velocity, static_cast<float>(last_ < 0 ? note : last_),
                   kPlaces[slot.place]);
  slot.since = ++events_;
  last_ = note;
}

void Synth::NoteOff(int note) {
  for (Slot& slot : slots_) {
    if (!slot.voice.held() || slot.voice.note() != note) continue;
    slot.voice.Release();
    slot.since = ++events_;
  }
}

void Synth::ReleaseAll() {
  ++events_;
  for (Slot& slot : slots_) {
    if (!slot.voice.held()) continue;
    slot.voice.Release();
    slot.since = events_;
  }
}

void Synth::Silence() {
  for (Slot& slot : slots_) slot.voice.Silence();
  last_ = -1;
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
    quiet_ = false;
  } else {
    controls_.Follow(patch, smoothing_);
  }
  Frame mix;
  for (Slot& slot : slots_) {
    Voice& voice = slot.voice;
    if (voice.idle()) continue;
    const Frame out = voice.Next(patch, controls_, lfo, bend_semitones_, sample_rate_, smoothing_);
    mix.left += out.left;
    mix.right += out.right;
  }
  return {std::tanh(kHeadroom * mix.left), std::tanh(kHeadroom * mix.right)};
}

std::uint32_t Synth::sounding() const {
  std::uint32_t bits = 0;
  for (size_t i = 0; i < slots_.size(); ++i)
    if (!slots_[i].voice.idle()) bits |= 1u << i;
  return bits;
}

}  // namespace polymoon
