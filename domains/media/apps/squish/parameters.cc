#include "domains/media/apps/squish/parameters.h"

#include "domains/media/libs/audio/plugin/parameters.h"

namespace squish {
namespace {

constexpr float kNoCut = 20.0f;  // Where the low cut reads "Off".

constinit const audio::Unit kRatios = {
    [](float ratio, int) { return juce::String(ratio, 1) + ":1"; },
    [](const juce::String& text) { return text.getFloatValue(); }};

// Tenths count for a quick attack.
constinit const audio::Unit kQuickSeconds = {
    [](float s, int length) {
      return s < 0.00995f ? juce::String(s * 1000.0f, 1) + " ms"
                          : audio::kSeconds.format(s, length);
    },
    [](const juce::String& text) { return audio::kSeconds.parse(text); }};

constinit const audio::Unit kCut = {
    [](float hz, int length) {
      return hz < kNoCut + 0.5f ? juce::String("Off") : audio::kHertz.format(hz, length);
    },
    [](const juce::String& text) {
      return text.containsIgnoreCase("off") ? kNoCut : audio::kHertz.parse(text);
    }};

}  // namespace

juce::AudioProcessorValueTreeState::ParameterLayout CreateParameters() {
  const audio::CompressorSettings initial;
  juce::AudioProcessorValueTreeState::ParameterLayout layout;
  layout.add(
      audio::Float(id::kThreshold, "Threshold", {-50.0f, 0.0f, -20.0f}, initial.threshold_db,
                   audio::kDecibels),
      audio::Float(id::kRatio, "Ratio", {1.0f, 20.0f, 4.0f}, initial.ratio, kRatios),
      audio::Float(id::kKnee, "Knee", {0.0f, 24.0f, 12.0f}, initial.knee_db, audio::kDecibels),
      audio::FloatOn(id::kAttack, "Attack", audio::Ratios(0.0001f, 0.2f), initial.attack_s,
                     kQuickSeconds),
      audio::FloatOn(id::kRelease, "Release", audio::Ratios(0.005f, 2.0f), initial.release_s,
                     kQuickSeconds),
      audio::Choice(id::kSidechain, "Sidechain", {"Off", "On"}, initial.external ? 1 : 0),
      audio::FloatOn(id::kLowCut, "Low Cut", audio::Ratios(kNoCut, 500.0f), kNoCut, kCut),
      audio::Float(id::kMakeup, "Makeup", {0.0f, 24.0f, 9.0f}, initial.makeup_db, audio::kDecibels),
      audio::Float(id::kMix, "Mix", {0.0f, 1.0f, 0.5f}, initial.mix, audio::kPercent));
  return layout;
}

const std::vector<audio::FactorySound>& FactorySounds() {
  static const std::vector<audio::FactorySound> kSounds{
      {"Init", {}},
      {"Steady Voice",
       {{id::kThreshold, -24.0f},
        {id::kKnee, 12.0f},
        {id::kAttack, 0.005f},
        {id::kRelease, 0.12f},
        {id::kLowCut, 90.0f},
        {id::kMakeup, 6.0f}}},
      {"Even Bass",
       {{id::kThreshold, -20.0f},
        {id::kRatio, 4.0f},
        {id::kAttack, 0.02f},
        {id::kRelease, 0.15f},
        {id::kMakeup, 5.0f}}},
      {"Drum Snap",
       {{id::kRatio, 4.0f},
        {id::kKnee, 3.0f},
        {id::kAttack, 0.03f},
        {id::kRelease, 0.08f},
        {id::kLowCut, 80.0f},
        {id::kMakeup, 4.0f}}},
      {"Mix Glue",
       {{id::kThreshold, -14.0f},
        {id::kRatio, 2.0f},
        {id::kKnee, 12.0f},
        {id::kAttack, 0.03f},
        {id::kRelease, 0.25f},
        {id::kLowCut, 100.0f},
        {id::kMakeup, 1.5f}}},
      {"Parallel Drums",
       {{id::kThreshold, -35.0f},
        {id::kRatio, 10.0f},
        {id::kAttack, 0.001f},
        {id::kMakeup, 16.0f},
        {id::kMix, 0.4f}}},
      {"Duck for the Kick",
       {{id::kThreshold, -30.0f},
        {id::kRatio, 8.0f},
        {id::kAttack, 0.001f},
        {id::kRelease, 0.16f},
        {id::kSidechain, 1.0f}}},
      {"Pancake Moon",
       {{id::kThreshold, -40.0f},
        {id::kRatio, 20.0f},
        {id::kKnee, 0.0f},
        {id::kAttack, 0.0003f},
        {id::kRelease, 0.05f},
        {id::kMakeup, 24.0f}}},
  };
  return kSounds;
}

SettingsReader::SettingsReader(const juce::AudioProcessorValueTreeState& state)
    : threshold_(*state.getRawParameterValue(id::kThreshold)),
      ratio_(*state.getRawParameterValue(id::kRatio)),
      knee_(*state.getRawParameterValue(id::kKnee)),
      attack_(*state.getRawParameterValue(id::kAttack)),
      release_(*state.getRawParameterValue(id::kRelease)),
      sidechain_(*state.getRawParameterValue(id::kSidechain)),
      low_cut_(*state.getRawParameterValue(id::kLowCut)),
      makeup_(*state.getRawParameterValue(id::kMakeup)),
      mix_(*state.getRawParameterValue(id::kMix)) {}

audio::CompressorSettings SettingsReader::Read() const {
  const float low_cut = low_cut_;
  return {.threshold_db = threshold_,
          .ratio = ratio_,
          .knee_db = knee_,
          .attack_s = attack_,
          .release_s = release_,
          .low_cut_hz = low_cut < kNoCut + 0.5f ? 0.0f : low_cut,
          .makeup_db = makeup_,
          .mix = mix_,
          .external = sidechain_ >= 0.5f};
}

}  // namespace squish
