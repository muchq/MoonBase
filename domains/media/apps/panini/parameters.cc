#include "domains/media/apps/panini/parameters.h"

#include "domains/media/libs/audio/plugin/parameters.h"

namespace panini {
namespace {

constexpr float kMostGain = 18.0f;
constexpr int kLater = 2;  // After those of 1.0.0, so that an Audio Unit keeps their numbers.
constexpr float kShelf = 1.0f, kCut12 = 2.0f, kCut24 = 3.0f, kCut48 = 4.0f;  // Of kKinds.
constexpr float kSide = 2.0f;                                                // Of kChannels.
constexpr float kSmooth = audio::EqualizerBand::kSmooth;

}  // namespace

juce::AudioProcessorValueTreeState::ParameterLayout CreateParameters() {
  juce::StringArray kinds;
  for (const auto& kind : kKinds) kinds.add(kind.name);
  juce::AudioProcessorValueTreeState::ParameterLayout layout;
  const auto add = [&](const BandIds& ids, float hz, float octaves) {
    const juce::String name = juce::String(ids.name) + " ";
    if (ids.shape != nullptr)
      layout.add(audio::Choice(ids.shape, name + "Type", kinds, static_cast<int>(kShelf)));
    layout.add(
        audio::FloatOn(ids.freq, name + "Freq", audio::Ratios(20.0f, 20000.0f), hz, audio::kHertz),
        audio::Float(ids.gain, name + "Gain", {-kMostGain, kMostGain, 0.0f}, 0.0f, audio::kGain),
        audio::FloatOn(ids.width, name + "Width", audio::Ratios(0.1f, 4.0f), octaves,
                       audio::kWidth),
        audio::Choice(ids.on, name + "On", {"Off", "On"}, 1));
  };
  add(kBands[0], 100.0f, kSmooth);
  add(kBands[1], 400.0f, 1.0f);
  add(kBands[2], 2500.0f, 1.0f);
  add(kBands[3], 8000.0f, kSmooth);
  juce::StringArray channels;
  for (const char* name : kChannels) channels.add(name);
  for (const auto& ids : kBands)
    layout.add(audio::Choice(ids.channel, juce::String(ids.name) + " Channel", channels, 0, kLater),
               audio::Float(ids.range, juce::String(ids.name) + " Range",
                            {-kMostGain, kMostGain, 0.0f}, 0.0f, audio::kGain, kLater),
               audio::Float(ids.threshold, juce::String(ids.name) + " Threshold",
                            {-60.0f, 0.0f, -30.0f}, -24.0f, audio::kGain, kLater));
  layout.add(
      audio::Float(kOutput, "Output Level", {-kMostGain, kMostGain, 0.0f}, 0.0f, audio::kGain));
  return layout;
}

const std::vector<audio::FactorySound>& FactorySounds() {
  static const std::vector<audio::FactorySound> kSounds{
      {"Init", {}},
      {"Clear Vocal",
       {{"low_shape", kCut12},
        {"low_freq", 90.0f},
        {"low_mid_freq", 300.0f},
        {"low_mid_gain", -3.0f},
        {"low_mid_width", 1.2f},
        {"high_mid_freq", 3500.0f},
        {"high_mid_gain", 3.0f},
        {"high_mid_width", 1.2f},
        {"high_freq", 10000.0f},
        {"high_gain", 2.5f}}},
      {"Less Mud", {{"low_mid_freq", 280.0f}, {"low_mid_gain", -4.5f}, {"low_mid_width", 1.4f}}},
      {"Less Harsh",
       {{"high_mid_freq", 3200.0f},
        {"high_mid_gain", -4.0f},
        {"high_mid_width", 0.8f},
        {"high_gain", -1.5f}}},
      {"Air", {{"high_freq", 12000.0f}, {"high_gain", 5.0f}}},
      {"Warm and Dark", {{"low_freq", 140.0f}, {"low_gain", 2.5f}, {"high_gain", -5.0f}}},
      {"Smile",
       {{"low_freq", 90.0f},
        {"low_gain", 4.0f},
        {"low_mid_freq", 600.0f},
        {"low_mid_gain", -2.5f},
        {"low_mid_width", 2.0f},
        {"high_gain", 4.0f}}},
      {"Kick with a Click",
       {{"low_shape", 0.0f},
        {"low_freq", 60.0f},
        {"low_gain", 5.0f},
        {"low_width", 1.0f},
        {"low_mid_freq", 350.0f},
        {"low_mid_gain", -5.0f},
        {"low_mid_width", 1.2f},
        {"high_mid_freq", 4000.0f},
        {"high_mid_gain", 4.0f}}},
      {"Snare Crack",
       {{"low_shape", kCut24},
        {"low_freq", 100.0f},
        {"low_mid_freq", 200.0f},
        {"low_mid_gain", 3.0f},
        {"low_mid_width", 0.8f},
        {"high_mid_freq", 5000.0f},
        {"high_mid_gain", 4.0f}}},
      {"No Rumble", {{"low_shape", kCut48}, {"low_freq", 35.0f}}},
      {"Bass in the Middle", {{"low_shape", kCut24}, {"low_freq", 120.0f}, {"low_channel", kSide}}},
      {"Wide Air",
       {{"high_freq", 9000.0f},
        {"high_gain", 4.0f},
        {"high_channel", kSide},
        {"low_mid_freq", 250.0f},
        {"low_mid_gain", -2.5f},
        {"low_mid_channel", kSide}}},
      {"De-Ess",
       {{"high_mid_freq", 6500.0f},
        {"high_mid_width", 1.2f},
        {"high_mid_range", -9.0f},
        {"high_mid_threshold", -36.0f}}},
      {"Tame the Boom",
       {{"low_mid_freq", 120.0f},
        {"low_mid_width", 1.4f},
        {"low_mid_range", -8.0f},
        {"low_mid_threshold", -20.0f}}},
      {"Telephone",
       {{"low_shape", kCut24},
        {"low_freq", 400.0f},
        {"high_mid_freq", 1500.0f},
        {"high_mid_gain", 6.0f},
        {"high_mid_width", 1.2f},
        {"high_shape", kCut24},
        {"high_freq", 3200.0f}}},
  };
  return kSounds;
}

SettingsReader::SettingsReader(const juce::AudioProcessorValueTreeState& state)
    : output_(dynamic_cast<const juce::AudioParameterFloat&>(*state.getParameter(kOutput))) {
  const auto amount = [&](const char* id) -> const juce::AudioParameterFloat& {
    return dynamic_cast<const juce::AudioParameterFloat&>(*state.getParameter(id));
  };
  const auto choice = [&](const char* id) -> const juce::AudioParameterChoice& {
    return dynamic_cast<const juce::AudioParameterChoice&>(*state.getParameter(id));
  };
  for (const auto& ids : kBands)
    bands_.push_back({ids.shape == nullptr ? nullptr : &choice(ids.shape), amount(ids.freq),
                      amount(ids.gain), amount(ids.width), choice(ids.on), choice(ids.channel),
                      amount(ids.range), amount(ids.threshold)});
}

audio::EqualizerSettings SettingsReader::Read() const {
  audio::EqualizerSettings settings;
  for (size_t i = 0; i < bands_.size(); ++i) {
    const Band& band = bands_[i];
    const Kind& kind =
        kKinds[band.shape == nullptr ? 0 : static_cast<size_t>(band.shape->getIndex())];
    settings.bands[i] = {.shape = i == 0 ? kind.low : kind.high,
                         .slope = kind.slope,
                         .on = band.on.getIndex() == 1,
                         .on_mid = band.channel.getIndex() != 2,
                         .on_side = band.channel.getIndex() != 1,
                         .hz = band.freq,
                         .gain_db = band.gain,
                         .octaves = band.width,
                         .range_db = band.range,
                         .threshold_db = band.threshold};
  }
  settings.output_db = output_;
  return settings;
}

}  // namespace panini
