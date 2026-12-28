#include "domains/media/apps/billionaire/synth.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <numbers>

#include "domains/media/apps/billionaire/waves.h"

namespace billionaire {
namespace {

using audio::Approach;

// One over the ratio below which an operator fades away.
constexpr float kSlowest = 4.0f;

// Leaves room for a chord: four notes together reach about full level.
constexpr float kHeadroom = 0.4f;

// How far the last operator pushes its own phase at full feedback, in radians. Past
// one it is a saw, and soon after that it is noise.
constexpr float kDeepestFeedback = 1.4f;

// The highest frequency there is, in cycles a sample.
constexpr float kTop = 0.5f;

constexpr float kTurn = 2.0f * std::numbers::pi_v<float>;

// Modulation spreads a sine out, and whatever passes the top folds back as noise. So an
// operator is only modulated as far as there is room for. By Carson's rule it reaches
// as high as its pitch swings, and past that by what swings it.
struct Reach {
  float loud = 0.0f;
  float swing = 0.0f;  // The fastest it ever turns, in cycles a sample.
  float top = 0.0f;    // The highest partial that counts.
};
constexpr float kSkirt = 2.0f;          // How many times that is, to be clean.
constexpr float kFeedbackReach = 8.0f;  // Harmonics, for each radian of feedback.

// A bright wave leaves this much of the range for what it modulates.
constexpr float kModulatorShare = 0.125f;

float Squared(float value) { return value * value; }

// How far from the middle full spread puts the notches of each side.
constexpr float kNotchesApart = 0.4f;

// Where a clean sub ends and the rest begins: here, or for a higher note as many times
// its fundamental, which only one of them should have.
constexpr float kSubTop = 150.0f;
constexpr float kSubReach = 2.7f;

// How long a voice that is cut takes to fade, in seconds.
constexpr float kCut = 0.01f;

// One over how far up the envelope is when a note starts to fade out for good.
constexpr float kFadesFrom = 30.0f;

audio::FilterType TypeOf(FilterChoice choice) {
  switch (choice) {
    case FilterChoice::kHighPass:
      return audio::FilterType::kHighPass;
    case FilterChoice::kBandPass:
      return audio::FilterType::kBandPass;
    default:  // Off is only heard while it fades, as the simplest of them.
      return audio::FilterType::kLowPass;
  }
}

Controls::Values Targets(const Patch& patch) {
  const Algorithm& wiring = patch.wiring();
  Controls::Values to{};
  // Those heard together are as loud as one. A clean sub is not one of them.
  const bool alone = patch.clean_sub && wiring.has_sub();
  const size_t together = wiring.voices() - (alone ? 1 : 0);
  for (size_t i = 0; i < kOperators; ++i) {
    to.ratio[i] = patch.operators[i].ratio();
    to.level[i] = patch.operators[i].level;
    to.heard[i] = !wiring.heard[i]  ? 0.0f
                  : alone && i == 0 ? 1.0f
                                    : 1.0f / std::sqrt(static_cast<float>(together));
    for (size_t j = 0; j < kOperators; ++j) to.into[i][j] = wiring.into[i][j] ? 1.0f : 0.0f;
    to.wave[i][static_cast<size_t>(patch.operators[i].wave)] = 1.0f;
  }
  to.feedback = patch.feedback;
  to.tune = patch.tune_semitones;
  to.gain = patch.level;
  to.spread = patch.spread;
  to.velocity = patch.velocity;
  const bool notched = patch.filter == FilterChoice::kNotches;
  to.filtered = patch.filter == FilterChoice::kOff || notched ? 0.0f : 1.0f;
  to.notched = notched ? 1.0f : 0.0f;
  to.cutoff_log2 = std::log2(patch.cutoff_hz);
  to.resonance = patch.resonance;
  to.drive_db = patch.drive_db;
  to.key_track = patch.key_track;
  to.distortion = patch.distortion;
  to.tone_log2 = std::log2(patch.tone_hz);
  to.clean_sub = alone ? 1.0f : 0.0f;
  return to;
}

}  // namespace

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

void Voice::Start(int note, float velocity, float from, float place) {
  if (idle() || note != note_) glide_ = from - static_cast<float>(note);
  if (idle()) {
    operators_ = {};
    filter_.Reset();
    sides_ = {};
    wide_ = false;
    fed_back_ = {};
    left_ = 1.0f;
    gain_.Snap(velocity);
    moving_.Snap(place);
  }
  note_ = note;
  held_ = true;
  cut_ = false;
  sounding_ = true;
  velocity_ = velocity;
  place_ = place;
  for (Playing& op : operators_) op.envelope.Gate(true);
}

void Voice::Move(int note) {
  glide_ += static_cast<float>(note_ - note);
  note_ = note;
  place_ = 0.0f;
}

void Voice::Cut() {
  Release();
  cut_ = true;
}

void Voice::Release() {
  held_ = false;
  for (Playing& op : operators_) op.envelope.Gate(false);
}

void Voice::Drop() {
  const Frame last = last_;
  Silence();
  last_ = tail_ = last;
  fading_ = 1.0f;
}

void Voice::Silence() {
  held_ = sounding_ = false;
  last_ = tail_ = {};
  fading_ = 0.0f;
}

Frame Voice::Next(const Patch& patch, const Controls& controls, const Levels& levels,
                  float bend_semitones, float sample_rate, float smoothing) {
  const auto moved = [&](float Depths::*depth) { return controls.depths.Of(depth, levels); };
  const auto share = [&](float knob, float Depths::*depth) {
    return std::clamp(knob + moved(depth), 0.0f, 1.0f);
  };
  const Controls::Values& now = controls.now;

  glide_ -= Approach(patch.glide_s, 0.01f, sample_rate) * glide_;
  const float note = static_cast<float>(note_) + glide_ + bend_semitones + now.tune +
                     moved(&Depths::tune_semitones);
  const float pitch = 440.0f * std::exp2((note - 69.0f) / 12.0f) / sample_rate;
  const float softened = 1.0f - now.velocity * (1.0f - gain_.Next(velocity_, smoothing));

  std::array<Reach, kOperators> reach;
  std::array<float, kOperators> out{};
  float sum = 0.0f;
  float loudest = 0.0f;  // Of those that are heard.
  bool sounding = false;
  for (size_t i = kOperators; i-- > 0;) {
    Playing& op = operators_[i];
    levels_[i] = op.envelope.Next(patch.operators[i].contour, sample_rate);
    const float ratio = now.ratio[i] + moved(kRatioDepths[i]) + moved(kFineDepths[i]);
    const float increment = pitch * std::max(ratio, 0.0f);
    const float struck = levels_[i] * softened;
    const float loud = struck * Squared(share(now.level[i], kLevelDepths[i]));

    std::array<float, kOperators> pushes{};  // How far each modulator swings it, in cycles.
    float swing = 0.0f;
    for (size_t j = i + 1; j < kOperators; ++j) {
      pushes[j] = now.into[j][i] * kDeepest * reach[j].loud * reach[j].swing;
      swing += pushes[j];
    }
    reach[i] = {.loud = loud, .swing = increment, .top = increment};
    float phase = 0.0f;
    float skirt = 0.0f;
    for (size_t j = i + 1; j < kOperators; ++j) {
      if (pushes[j] <= 0.0f) continue;
      const float room = kTop - increment - kSkirt * reach[j].top;
      const float fits = std::clamp(room / swing, 0.0f, 1.0f);
      phase += fits * now.into[j][i] * kDeepest * out[j];
      reach[i].swing += fits * pushes[j];
      const float deep = fits * now.into[j][i] * kDeepest * reach[j].loud;
      skirt = std::max(skirt, std::min(deep, 1.0f) * kSkirt * reach[j].top);
    }
    reach[i].top = reach[i].swing;
    if (i == kOperators - 1) {
      const float most = std::max(kTop / increment - 1.0f, 0.0f) / kFeedbackReach;
      const float deep = std::min(
          kDeepestFeedback * Squared(share(now.feedback, &Depths::feedback)) * struck, most);
      reach[i].top = increment * (1.0f + kFeedbackReach * deep);
      // The steep side of a saw.
      reach[i].swing = std::min(increment / std::max(1.0f - deep, 0.01f), reach[i].top);
      phase = deep * (fed_back_[0] + fed_back_[1]) / 2.0f;
    }
    op.phase += static_cast<double>(increment);
    op.phase -= std::floor(op.phase);
    const double turned = op.phase + static_cast<double>(phase / kTurn);
    const float sine = std::sin(kTurn * static_cast<float>(turned));
    if (i == kOperators - 1) fed_back_ = {sine, fed_back_[0]};

    // A brighter wave is as many sines as there is room for.
    const auto& mix = now.wave[i];
    float wave = mix[0] * sine;
    if (mix[0] < 0.9999f) {
      float modulates = 0.0f;
      for (float into : now.into[i]) modulates = std::max(modulates, into);
      const float top = std::lerp(kTop, kModulatorShare * kTop, modulates);
      const auto within = [&](float most) { return (most - skirt) / reach[i].top; };
      const float partials = within(top);
      // What it modulates makes room for it as if it did so fully, or room would open
      // all at once as it is wired up.
      const float then = within(kModulatorShare * kTop);
      float steepest = mix[0];
      for (size_t w = 1; w < mix.size(); ++w) {
        if (mix[w] < 1e-5f) continue;
        const Waves::Part part = Waves::Get().With(static_cast<Wave>(w), partials);
        wave += mix[w] * part.At(turned);
        const bool same = modulates <= 0.0f || modulates >= 1.0f;
        steepest += mix[w] * (same ? part : Waves::Get().With(static_cast<Wave>(w), then)).steepest;
      }
      reach[i].swing *= steepest;
      reach[i].top *= std::lerp(Waves::Most(then), 1.0f, mix[0]);
    }
    reach[i].top += mix[0] * skirt;  // A brighter wave has made room for it.
    // None is left by the time its pitch is past the top, or has come to a stop, which no
    // knob can do.
    out[i] = loud * wave * std::clamp(20.0f * (kTop - increment), 0.0f, 1.0f) *
             std::clamp(kSlowest * ratio, 0.0f, 1.0f);
    sum += now.heard[i] * out[i];
    loudest = std::max(loudest, std::min(1.0f, 4.0f * now.heard[i]) * levels_[i]);
    if (now.heard[i] > 1e-3f && !op.envelope.idle()) sounding = true;
  }
  const float step = 1.0f / (kCut * sample_rate);
  left_ = std::clamp(left_ + (cut_ ? -step : step), 0.0f, 1.0f);
  fading_ = std::max(fading_ - step, 0.0f);
  if ((!sounding && fading_ <= 0.0f) || left_ <= 0.0f) Silence();

  // What goes round all that follows.
  const float sub = now.clean_sub * now.heard[0] * out[0];
  float rest = sum - sub;
  // The knob is where middle C's cutoff stands.
  const float cutoff = std::min(std::exp2(now.cutoff_log2 + now.key_track * (note - 60.0f) / 12.0f +
                                          moved(&Depths::cutoff_octaves)),
                                20000.0f);
  const float resonance = now.resonance + moved(&Depths::resonance);
  const float drive = std::clamp(now.drive_db + moved(&Depths::drive_db), 0.0f, kDeepestDrive);
  if (now.filtered > 1e-4f) {
    // It can sing by itself, so it closes as the note does.
    const float open = std::min(1.0f, 4.0f * loudest);
    const audio::LadderSettings settings{TypeOf(patch.filter), patch.slope, cutoff, resonance,
                                         drive};
    rest = std::lerp(rest, open * filter_.Process(rest, settings, sample_rate, smoothing),
                     now.filtered);
  } else {
    filter_.Reset();
  }

  const float spread = std::clamp(now.spread + moved(&Depths::spread), -1.0f, 1.0f);
  const float distortion = share(now.distortion, &Depths::distortion);
  std::array<float, 2> both{rest, rest};
  const float apart = kNotchesApart * spread;
  const float above_sub = std::max(kSubTop, kSubReach * pitch * sample_rate);
  // Once they part, each side has a past of its own to keep.
  const bool wide = now.notched > 1e-4f && (wide_ || std::abs(apart) > 1e-4f);
  if (wide && !wide_) sides_[1] = sides_[0];
  wide_ = wide;
  for (size_t i = 0; i < (wide ? 2 : 1); ++i) {
    Side& side = sides_[i];
    float& sample = both[i];
    if (now.notched > 1e-4f) {
      // Not quite in the same places on both sides, for a wide sound.
      const float at = cutoff * (1.0f + (i == 0 ? -apart : apart));
      const audio::NotchesSettings settings{patch.slope, at, resonance, drive};
      sample = std::lerp(sample, side.notches.Process(sample, settings, sample_rate, smoothing),
                         now.notched);
    } else {
      side.notches.Reset();
    }
    if (distortion > 0.0f) {
      const float tone = std::exp2(now.tone_log2 + moved(&Depths::tone_octaves));
      sample = side.distortion.Process(sample, {distortion, std::clamp(tone, 20.0f, 20000.0f)},
                                       sample_rate);
    } else {
      side.distortion.Reset();
    }
    if (now.clean_sub > 1e-4f) {
      const float above = side.room.Process(
          sample, {audio::FilterType::kHighPass, FilterSlope::k24, above_sub, 0.4f}, sample_rate,
          smoothing);
      sample = std::lerp(sample, above, now.clean_sub);
    } else {
      side.room.Reset();
    }
  }
  if (!wide) both[1] = both[0];
  // All that gain would leave a cut to hear at the end of a release.
  const float fade = std::clamp(kFadesFrom * (loudest - audio::Envelope::kSilence), 0.0f, 1.0f);
  for (float& side : both) side *= fade;

  const float gain =
      left_ * std::min(now.gain * std::pow(10.0f, moved(&Depths::level_db) / 20.0f), 1.0f);
  const Frame places = audio::Pan(1.0f, moving_.Next(place_, smoothing) * spread);
  last_ = {gain * (sub + places.left * both[0]) + fading_ * tail_.left,
           gain * (sub + places.right * both[1]) + fading_ * tail_.right};
  return last_;
}

void Synth::Prepare(float sample_rate) {
  sample_rate_ = sample_rate;
  smoothing_ = Approach(0.02f, 0.01f, sample_rate);
  Waves::Get();  // While there is time.
  Silence();
}

void Synth::NoteOn(int note, float velocity) {
  keys_.Press(note);
  if (mode_ == VoiceMode::kLegato && keys_.size() > 1 && newest().held()) {
    voices_.Move(note);
    return;
  }
  if (mode_ == VoiceMode::kPoly) {
    voices_.NoteOn(note, velocity);
  } else {
    voices_.Solo(note, velocity, mode_ == VoiceMode::kMono);
  }
  struck_ = true;
}

void Synth::NoteOff(int note) {
  keys_.Release(note);
  if (mode_ != VoiceMode::kPoly && !keys_.empty() && newest().held()) {
    voices_.Move(keys_.top());
  } else {
    voices_.NoteOff(note);
  }
}

void Synth::ReleaseAll() {
  keys_.Clear();
  voices_.ReleaseAll();
}

void Synth::Follow(const audio::Song& song, const Patch& patch) {
  for (size_t i = 0; i < lfos_.size(); ++i)
    lfos_[i].Follow(song, patch.swings[i].sync, patch.swings[i].run);
  if (mode_ == VoiceMode::kPoly && patch.voice_mode != mode_ && !keys_.empty())
    voices_.Keep(keys_.top());
  mode_ = patch.voice_mode;
}

void Synth::Silence() {
  keys_.Clear();
  voices_.Silence();
  quiet_ = true;
}

Frame Synth::Next(const Patch& patch) {
  Levels levels;
  for (size_t i = 0; i < lfos_.size(); ++i) {
    const Swing& swing = patch.swings[i];
    if (struck_ && swing.run != LfoRun::kFree) lfos_[i].Restart();
    levels[i] = lfos_[i].Next(swing.shape, swing.hz, sample_rate_, smoothing_, swing.run);
  }
  struck_ = false;
  if (sounding() == 0) {
    quiet_ = true;
    return {};
  }
  if (quiet_) {  // Nobody hears a knob jump.
    controls_.Snap(patch);
    for (size_t i = 0; i < lfos_.size(); ++i)
      levels[i] =
          lfos_[i].Settle(patch.swings[i].shape, sample_rate_, smoothing_, patch.swings[i].run);
    quiet_ = false;
  } else {
    controls_.Follow(patch, smoothing_);
  }
  Frame mix;
  voices_.Each([&](Voice& voice) {
    const Frame out =
        voice.Next(patch, controls_, levels, bend_semitones_, sample_rate_, smoothing_);
    mix.left += out.left;
    mix.right += out.right;
  });
  return {std::tanh(kHeadroom * mix.left), std::tanh(kHeadroom * mix.right)};
}

float Passed(const Patch& patch, float hz) {
  if (patch.filter == FilterChoice::kOff) return 1.0f;
  if (patch.filter == FilterChoice::kNotches)
    return audio::Notches::Magnitude(
        hz, {patch.slope, patch.cutoff_hz, patch.resonance, patch.drive_db});
  return audio::Ladder::Magnitude(
      hz, {TypeOf(patch.filter), patch.slope, patch.cutoff_hz, patch.resonance, patch.drive_db});
}

float Shape(const Patch& patch, float cycles) {
  const Algorithm& wiring = patch.wiring();
  std::array<float, kOperators> out{};
  float sum = 0.0f;
  for (size_t i = kOperators; i-- > 0;) {
    float phase = 0.0f;
    for (size_t j = i + 1; j < kOperators; ++j)
      if (wiring.into[j][i]) phase += kDeepest * out[j];
    const Operator& op = patch.operators[i];
    const float loud = Squared(op.level);
    const float turned = kTurn * std::fmod(cycles * op.ratio(), 1.0f) + phase;
    // Feedback settles on whatever feeds itself.
    const float deep = i == kOperators - 1 ? kDeepestFeedback * Squared(patch.feedback) : 0.0f;
    float bent = 0.0f;
    for (int pass = 0; deep > 0.0f && pass < 12; ++pass)
      bent = (bent + deep * std::sin(turned + bent)) / 2.0f;
    const auto part = Waves::Get().With(op.wave, static_cast<float>(Waves::kMost));
    out[i] = loud * part.At(static_cast<double>((turned + bent) / kTurn));
    if (wiring.heard[i]) sum += out[i];
  }
  return sum;
}

}  // namespace billionaire
