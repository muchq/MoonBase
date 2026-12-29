#include "domains/media/apps/toasty/parameters.h"

#include "domains/media/libs/audio/plugin/parameters.h"

namespace toasty {
namespace {

constexpr float kOpen = 20000.0f;  // Where the tone reads "Open".
constexpr float kNearlyOpen = kOpen - 5.0f;

constinit const audio::Unit kTones = {
    [](float hz, int length) {
      return hz > kNearlyOpen ? juce::String("Open") : audio::kHertz.format(hz, length);
    },
    [](const juce::String& text) {
      return text.containsIgnoreCase("open") ? kOpen : audio::kHertz.parse(text);
    }};

float Of(audio::OverdriveShape shape) { return static_cast<float>(shape); }

}  // namespace

juce::AudioProcessorValueTreeState::ParameterLayout CreateParameters() {
  const audio::OverdriveSettings initial;
  juce::AudioProcessorValueTreeState::ParameterLayout layout;
  layout.add(
      audio::Float(id::kDrive, "Drive", {0.0f, audio::kMostDriveDb, audio::kMostDriveDb / 2.0f},
                   initial.drive_db, audio::kDecibels),
      audio::Choice(id::kShape, "Shape", {"Tape", "Tube", "Clip", "Fold"},
                    static_cast<int>(initial.shape)),
      audio::FloatOn(id::kTone, "Tone", audio::Ratios(500.0f, kOpen), kOpen, kTones),
      audio::Float(id::kOutput, "Output", {-24.0f, 24.0f, 0.0f}, initial.output_db, audio::kGain),
      audio::Float(id::kMix, "Mix", {0.0f, 1.0f, 0.5f}, initial.mix, audio::kPercent));
  return layout;
}

const std::vector<audio::FactorySound>& FactorySounds() {
  using audio::OverdriveShape;
  static const std::vector<audio::FactorySound> kSounds{
      {"Init", {}},
      {"Barely Toasted", {{id::kDrive, 6.0f}, {id::kTone, 14000.0f}}},
      {"Golden Brown",
       {{id::kDrive, 14.0f}, {id::kShape, Of(OverdriveShape::kTube)}, {id::kTone, 9000.0f}}},
      {"Buttered Bass",
       {{id::kDrive, 20.0f},
        {id::kShape, Of(OverdriveShape::kTube)},
        {id::kTone, 2500.0f},
        {id::kMix, 0.6f}}},
      {"Crunchy Drums",
       {{id::kDrive, 22.0f},
        {id::kShape, Of(OverdriveShape::kClip)},
        {id::kTone, 11000.0f},
        {id::kMix, 0.4f}}},
      {"Folded Over",
       {{id::kDrive, 24.0f}, {id::kShape, Of(OverdriveShape::kFold)}, {id::kTone, 7000.0f}}},
      {"Left It In Too Long", {{id::kDrive, 30.0f}, {id::kTone, 6000.0f}}},
      {"Smoke Alarm", {{id::kDrive, 36.0f}, {id::kShape, Of(OverdriveShape::kClip)}}},
  };
  return kSounds;
}

SettingsReader::SettingsReader(const juce::AudioProcessorValueTreeState& state)
    : drive_(*state.getRawParameterValue(id::kDrive)),
      shape_(*state.getRawParameterValue(id::kShape)),
      tone_(*state.getRawParameterValue(id::kTone)),
      output_(*state.getRawParameterValue(id::kOutput)),
      mix_(*state.getRawParameterValue(id::kMix)) {}

audio::OverdriveSettings SettingsReader::Read() const {
  const float tone = tone_;
  return {.shape = static_cast<audio::OverdriveShape>(juce::roundToInt(shape_.load())),
          .drive_db = drive_,
          .tone_hz = tone > kNearlyOpen ? 0.0f : tone,
          .output_db = output_,
          .mix = mix_};
}

}  // namespace toasty
