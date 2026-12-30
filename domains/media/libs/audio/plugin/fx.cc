#include "domains/media/libs/audio/plugin/fx.h"

#include <cstddef>

#include "domains/media/libs/audio/plugin/parameters.h"

namespace audio {
namespace {

constexpr int kDottedEighth = 7;  // In kEchoLengths.
static_assert(kEchoLengths[kDottedEighth].quarters == 0.75);
constexpr float kUnderTheTail = 90.0f;  // Under which a tail would only be mud.

bool On(float value) { return value >= 0.5f; }

}  // namespace

void AddFx(juce::AudioProcessorValueTreeState::ParameterLayout& layout, int version) {
  const EffectsSettings initial;
  const auto percent = [&](const char* id, const char* name, float value, float most = 1.0f) {
    return Float(id, name, {0.0f, most, most / 2.0f}, value, kPercent, version);
  };
  juce::StringArray notes{"Off"};
  for (const auto& note : kEchoLengths) notes.add(note.name);
  const auto off = [&](const char* id, const char* name) {
    return Choice(id, name, {"Off", "On"}, 0, version);
  };
  layout.add(off(fx::kDelayOn, "Delay On"),
             Choice(fx::kDelaySync, "Delay Sync", notes, kDottedEighth + 1, version),
             FloatOn(fx::kDelayTime, "Delay Time", Ratios(Delay::kShortest, Delay::kLongest),
                     initial.delay.time_s, kQuickSeconds, version),
             // Short of forever, as nothing here could stop it but the switch.
             percent(fx::kDelayFeedback, "Delay Feedback", initial.delay.feedback, 0.95f),
             off(fx::kDelayPingPong, "Delay Ping-Pong"),
             percent(fx::kDelayMix, "Delay Mix", initial.delay.mix),
             off(fx::kReverbOn, "Reverb On"),
             FloatOn(fx::kReverbSize, "Reverb Size", Ratios(Reverb::kSmallest, Reverb::kLargest),
                     initial.reverb.size_m, kMetres, version),
             FloatOn(fx::kReverbDecay, "Reverb Decay", Ratios(Reverb::kShortest, Reverb::kLongest),
                     initial.reverb.decay_s, kSeconds, version),
             percent(fx::kReverbDamping, "Reverb Damping", initial.reverb.damping),
             percent(fx::kReverbMix, "Reverb Mix", initial.reverb.mix));
}

std::vector<const char*> WithFx(std::vector<const char*> kept) {
  kept.insert(kept.end(), fx::kAll.begin(), fx::kAll.end());
  return kept;
}

Fx::Fx(const juce::AudioProcessorValueTreeState& state)
    : delay_(*state.getRawParameterValue(fx::kDelayOn)),
      sync_(*state.getRawParameterValue(fx::kDelaySync)),
      time_(*state.getRawParameterValue(fx::kDelayTime)),
      feedback_(*state.getRawParameterValue(fx::kDelayFeedback)),
      ping_pong_(*state.getRawParameterValue(fx::kDelayPingPong)),
      delay_mix_(*state.getRawParameterValue(fx::kDelayMix)),
      reverb_(*state.getRawParameterValue(fx::kReverbOn)),
      size_(*state.getRawParameterValue(fx::kReverbSize)),
      decay_(*state.getRawParameterValue(fx::kReverbDecay)),
      damping_(*state.getRawParameterValue(fx::kReverbDamping)),
      reverb_mix_(*state.getRawParameterValue(fx::kReverbMix)) {}

void Fx::Prepare(float sample_rate) {
  effects_.Prepare(sample_rate);
  behind_s_ = 0.0f;
  fading_s_ = 0.0f;
}

void Fx::Silence() {
  effects_.Reset();
  fading_s_ = 0.0f;
}

void Fx::Process(float* left, float* right, int samples) {
  effects_.Process(settings_, left, right, samples);
  behind_s_ = effects_.behind_s();
  fading_s_ = effects_.fading_s();
}

EffectsSettings Fx::Read(const Song& song) const {
  const auto note = static_cast<size_t>(juce::roundToInt(sync_.load()));
  return {
      .delay = {.time_s = note == 0 ? time_.load() : Delay::SecondsOf(kEchoLengths[note - 1], song),
                .feedback = feedback_,
                .ping_pong = On(ping_pong_),
                .mix = delay_mix_,
                .bypassed = !On(delay_)},
      .reverb = {.size_m = size_,
                 .decay_s = decay_,
                 .damping = damping_,
                 .low_cut_hz = kUnderTheTail,
                 .mix = reverb_mix_,
                 .bypassed = !On(reverb_)}};
}

double Fx::Tail() const {
  EffectsSettings settings = Read({});
  // The host can change the tempo without a word until the next block, so leave room for any.
  if (On(sync_)) settings.delay.time_s = Delay::kLongest;
  double seconds = fading_s_;
  if (!settings.delay.bypassed) seconds += Delay::TailAfterAChange(settings.delay, behind_s_);
  if (!settings.reverb.bypassed) seconds += Reverb::Tail(settings.reverb);
  return seconds;
}

}  // namespace audio
