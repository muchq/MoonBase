#include "domains/media/apps/belfry/parameters.h"

#include "domains/media/libs/audio/plugin/parameters.h"

namespace belfry {
namespace {

using audio::Reverb;

constexpr float kInitialLowCut = 90.0f;

constinit const audio::Unit kMetres = {
    [](float metres, int) { return juce::String(metres, metres < 9.95f ? 1 : 0) + " m"; },
    [](const juce::String& text) { return text.getFloatValue(); }};

}  // namespace

juce::AudioProcessorValueTreeState::ParameterLayout CreateParameters() {
  const audio::ReverbSettings initial;
  const auto percent = [](const char* id, const char* name, float value) {
    return audio::Float(id, name, {0.0f, 1.0f, 0.5f}, value, audio::kPercent);
  };
  juce::AudioProcessorValueTreeState::ParameterLayout layout;
  layout.add(audio::FloatOn(id::kSize, "Size", audio::Ratios(Reverb::kSmallest, Reverb::kLargest),
                            initial.size_m, kMetres),
             audio::FloatOn(id::kDecay, "Decay", audio::Ratios(Reverb::kShortest, Reverb::kLongest),
                            initial.decay_s, audio::kSeconds),
             audio::Float(id::kPreDelay, "Pre-Delay", {0.0f, Reverb::kLongestPreDelay, 0.05f},
                          initial.pre_delay_s, audio::kSeconds),
             percent(id::kDamping, "Damping", initial.damping),
             audio::FloatOn(id::kLowCut, "Low Cut", audio::Ratios(audio::kNoLowCut, 1000.0f),
                            kInitialLowCut, audio::kLowCut),
             percent(id::kFlutter, "Flutter", initial.flutter),
             percent(id::kBats, "Bats", initial.flight),
             percent(id::kWidth, "Width", initial.width), percent(id::kMix, "Mix", initial.mix));
  return layout;
}

const std::vector<audio::FactorySound>& FactorySounds() {
  static const std::vector<audio::FactorySound> kSounds{
      {"Init", {}},
      {"Broom Cupboard",
       {{id::kSize, 3.2f},
        {id::kDecay, 0.4f},
        {id::kDamping, 0.6f},
        {id::kLowCut, 150.0f},
        {id::kWidth, 0.7f},
        {id::kMix, 0.25f}}},
      {"Village Chapel",
       {{id::kSize, 9.0f}, {id::kDecay, 1.4f}, {id::kPreDelay, 0.012f}, {id::kDamping, 0.35f}}},
      {"Sheet of Tin",
       {{id::kSize, 5.0f},
        {id::kDecay, 1.8f},
        {id::kDamping, 0.05f},
        {id::kLowCut, 250.0f},
        {id::kFlutter, 0.4f}}},
      {"Cathedral",
       {{id::kSize, 32.0f},
        {id::kDecay, 6.5f},
        {id::kPreDelay, 0.045f},
        {id::kDamping, 0.6f},
        {id::kMix, 0.35f}}},
      {"Bats at Dusk",
       {{id::kSize, 18.0f},
        {id::kDecay, 6.0f},
        {id::kDamping, 0.2f},
        {id::kLowCut, 140.0f},
        {id::kFlutter, 0.35f},
        {id::kBats, 0.35f},
        {id::kMix, 0.4f}}},
      {"The Whole Colony",
       {{id::kSize, 36.0f},
        {id::kDecay, 16.0f},
        {id::kDamping, 0.1f},
        {id::kLowCut, 200.0f},
        {id::kFlutter, 0.5f},
        {id::kBats, 0.9f},
        {id::kMix, 0.5f}}},
      {"Moth-Eaten",
       {{id::kSize, 7.0f},
        {id::kDecay, 2.2f},
        {id::kDamping, 0.7f},
        {id::kLowCut, 180.0f},
        {id::kFlutter, 1.0f},
        {id::kBats, 0.1f},
        {id::kMix, 0.45f}}},
      {"Midnight, Forever",
       {{id::kSize, 40.0f},
        {id::kDecay, 30.0f},
        {id::kPreDelay, 0.08f},
        {id::kDamping, 0.45f},
        {id::kLowCut, 120.0f},
        {id::kFlutter, 0.45f},
        {id::kMix, 0.5f}}},
  };
  return kSounds;
}

SettingsReader::SettingsReader(const juce::AudioProcessorValueTreeState& state)
    : size_(*state.getRawParameterValue(id::kSize)),
      decay_(*state.getRawParameterValue(id::kDecay)),
      pre_delay_(*state.getRawParameterValue(id::kPreDelay)),
      damping_(*state.getRawParameterValue(id::kDamping)),
      low_cut_(*state.getRawParameterValue(id::kLowCut)),
      flutter_(*state.getRawParameterValue(id::kFlutter)),
      bats_(*state.getRawParameterValue(id::kBats)),
      width_(*state.getRawParameterValue(id::kWidth)),
      mix_(*state.getRawParameterValue(id::kMix)) {}

audio::ReverbSettings SettingsReader::Read() const {
  const float low_cut = low_cut_;
  return {.size_m = size_,
          .decay_s = decay_,
          .pre_delay_s = pre_delay_,
          .damping = damping_,
          .flutter = flutter_,
          .flight = bats_,
          .low_cut_hz = low_cut >= audio::kNoLowCut + 0.5f ? low_cut : 0.0f,
          .width = width_,
          .mix = mix_};
}

}  // namespace belfry
