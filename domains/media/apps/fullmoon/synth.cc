#include "domains/media/apps/fullmoon/synth.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <numbers>

#include "domains/media/apps/fullmoon/waves.h"

namespace fullmoon {
namespace {

using audio::Approach;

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

audio::Envelope::Settings Settings(const Contour& contour) {
  return {contour.attack_s, contour.decay_s, contour.sustain, contour.release_s};
}

Controls::Values Targets(const Patch& patch) {
  const Algorithm& wiring = patch.wiring();
  Controls::Values to{};
  for (size_t i = 0; i < kOperators; ++i) {
    to.ratio[i] = patch.operators[i].ratio();
    to.level[i] = patch.operators[i].level;
    // Together they are as loud as one.
    to.heard[i] = wiring.heard[i] ? 1.0f / std::sqrt(static_cast<float>(wiring.voices())) : 0.0f;
    for (size_t j = 0; j < kOperators; ++j) to.into[i][j] = wiring.into[i][j] ? 1.0f : 0.0f;
    to.wave[i][static_cast<size_t>(patch.operators[i].wave)] = 1.0f;
  }
  to.feedback = patch.feedback;
  to.tune = patch.tune_semitones;
  to.gain = patch.level;
  to.spread = patch.spread;
  to.velocity = patch.velocity;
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
  if (idle()) {
    operators_ = {};
    fed_back_ = {};
    gain_.Snap(velocity);
    moving_.Snap(place);
  }
  note_ = note;
  held_ = true;
  sounding_ = true;
  glide_ = from - static_cast<float>(note);
  velocity_ = velocity;
  place_ = place;
  for (Playing& op : operators_) op.envelope.Gate(true);
}

void Voice::Release() {
  held_ = false;
  for (Playing& op : operators_) op.envelope.Gate(false);
}

void Voice::Silence() { held_ = sounding_ = false; }

Frame Voice::Next(const Patch& patch, const Controls& controls, float lfo, float bend_semitones,
                  float sample_rate, float smoothing) {
  const auto moved = [&](float Depths::*depth) { return controls.depths.Of(depth, {lfo}); };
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
  bool sounding = false;
  for (size_t i = kOperators; i-- > 0;) {
    Playing& op = operators_[i];
    levels_[i] = op.envelope.Next(Settings(patch.operators[i].contour), sample_rate);
    const float increment = pitch * now.ratio[i];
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
      const float partials =
          std::clamp((top - skirt) / reach[i].top, 1.0f, static_cast<float>(Waves::kMost));
      float steepest = mix[0];
      for (size_t w = 1; w < mix.size(); ++w) {
        if (mix[w] < 1e-5f) continue;
        const Waves::Part part = Waves::Get().With(static_cast<Wave>(w), partials);
        wave += mix[w] * part.At(turned);
        steepest += mix[w] * part.steepest;
      }
      reach[i].swing *= steepest;
      reach[i].top *= std::lerp(partials, 1.0f, mix[0]);
    }
    // None is left by the time its pitch is past the top.
    out[i] = loud * wave * std::clamp(20.0f * (kTop - increment), 0.0f, 1.0f);
    sum += now.heard[i] * out[i];
    if (now.heard[i] > 1e-3f && !op.envelope.idle()) sounding = true;
  }
  if (!sounding) Silence();

  const float gain = std::min(now.gain * std::pow(10.0f, moved(&Depths::level_db) / 20.0f), 1.0f);
  const float side = moving_.Next(place_, smoothing) *
                     std::clamp(now.spread + moved(&Depths::spread), -1.0f, 1.0f);
  return audio::Pan(gain * sum, side);
}

void Synth::Prepare(float sample_rate) {
  sample_rate_ = sample_rate;
  smoothing_ = Approach(0.02f, 0.01f, sample_rate);
  Waves::Get();  // While there is time.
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
    quiet_ = false;
  } else {
    controls_.Follow(patch, smoothing_);
  }
  Frame mix;
  voices_.Each([&](Voice& voice) {
    const Frame out = voice.Next(patch, controls_, lfo, bend_semitones_, sample_rate_, smoothing_);
    mix.left += out.left;
    mix.right += out.right;
  });
  return {std::tanh(kHeadroom * mix.left), std::tanh(kHeadroom * mix.right)};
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

}  // namespace fullmoon
