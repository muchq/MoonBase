#include "domains/media/apps/moonquake/parameters.h"

#include <cmath>

#include "domains/media/libs/audio/plugin/parameters.h"

namespace moonquake {
namespace {

// With the nearest note, to tune a kick to the song.
constexpr audio::Unit kPitch = {
    [](float value, int) {
      const juce::String hz(value, 1);
      const int note = juce::roundToInt(69.0f + 12.0f * std::log2(hz.getFloatValue() / 440.0f));
      return hz + " Hz " + juce::MidiMessage::getMidiNoteName(note, true, false, 3);
    },
    [](const juce::String& text) { return text.getFloatValue(); }};

}  // namespace

juce::AudioProcessorValueTreeState::ParameterLayout CreateParameters() {
  const Patch initial;
  constexpr audio::Range kShare{0.0f, 1.0f, 0.5f};
  return {
      audio::FloatOn(id::kTune, "Tune", audio::Ratios(25.0f, 200.0f), initial.tune_hz, kPitch),
      audio::Float(id::kDrop, "Drop", {0.0f, 72.0f, 36.0f}, initial.drop_semitones,
                   audio::kSemitones),
      audio::Float(id::kDropTime, "Drop Time", {0.005f, 1.0f, 0.12f}, initial.drop_s,
                   audio::kSeconds),
      audio::Float(id::kDropCurve, "Drop Curve", kShare, initial.drop_curve, audio::kPercent),
      audio::Choice(id::kKeyTrack, "Key Track", {"Off", "On"}, initial.key_track),
      audio::Float(id::kHold, "Hold", {0.0f, 0.5f, 0.1f}, initial.hold_s, audio::kSeconds),
      audio::Float(id::kDecay, "Decay", {0.02f, 3.0f, 0.4f}, initial.decay_s, audio::kSeconds),
      audio::Float(id::kDecayCurve, "Decay Curve", kShare, initial.decay_curve, audio::kPercent),
      // In the order of the enum.
      audio::Choice(id::kClickType, "Click Type", {"Tick", "Noise"},
                    static_cast<int>(initial.click_type)),
      audio::Float(id::kClick, "Click Level", kShare, initial.click, audio::kPercent),
      audio::FloatOn(id::kClickTone, "Click Tone", audio::Ratios(500.0f, 12000.0f),
                     initial.click_hz, audio::kHertz),
      audio::Float(id::kClickDecay, "Click Decay", {0.001f, 0.1f, 0.015f}, initial.click_s,
                   audio::kSeconds),
      audio::Float(id::kDrive, "Drive", {0.0f, 24.0f, 12.0f}, initial.drive_db, audio::kDecibels),
      audio::Float(id::kVelocity, "Velocity", kShare, initial.velocity, audio::kPercent),
      audio::Float(id::kLevel, "Level", {audio::kSilentDb, 0.0f, -12.0f}, initial.level_db,
                   audio::kDecibels),
  };
}

PatchReader::PatchReader(const juce::AudioProcessorValueTreeState& state)
    : key_track_(state.getRawParameterValue(id::kKeyTrack)),
      click_type_(state.getRawParameterValue(id::kClickType)) {
  for (size_t i = 0; i < kDials.size(); ++i) dials_[i] = state.getRawParameterValue(kDials[i].id);
}

Patch PatchReader::Read() const {
  Patch patch;
  for (size_t i = 0; i < kDials.size(); ++i) patch.*kDials[i].value = dials_[i]->load();
  patch.key_track = juce::roundToInt(key_track_->load()) == 1;
  patch.click_type = static_cast<ClickType>(juce::roundToInt(click_type_->load()));
  return patch;
}

}  // namespace moonquake
