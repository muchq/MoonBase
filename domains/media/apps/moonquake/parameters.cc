#include "domains/media/apps/moonquake/parameters.h"

#include <algorithm>
#include <cmath>

#include "domains/media/libs/audio/plugin/parameters.h"

namespace moonquake {
namespace {

constexpr audio::Unit kPitch = {[](float hz, int) { return PitchName(hz); },
                                [](const juce::String& text) { return text.getFloatValue(); }};

// Where one too quick to hear is none, for the knob and the sound to agree.
juce::NormalisableRange<float> DipTimes() {
  juce::NormalisableRange<float> scale(0.0f, 0.5f);
  scale.setSkewForCentre(0.08f);
  return {scale.start, scale.end,
          [scale](float, float, float along) { return scale.convertFrom0to1(along); },
          [scale](float, float, float seconds) { return scale.convertTo0to1(seconds); },
          [](float low, float high, float seconds) {
            return seconds < kShortestDip ? low : std::min(seconds, high);
          }};
}

}  // namespace

juce::String PitchName(float hz) {
  const juce::String text(hz, 1);
  const float exact = 69.0f + 12.0f * std::log2(text.getFloatValue() / 440.0f);
  const int note = juce::roundToInt(exact);
  const float off = exact - static_cast<float>(note);
  // As near as a tenth of a hertz can say, for the lowest notes.
  const char* const side = off > 0.05f ? " +" : off < -0.05f ? " -" : "";
  return text + " Hz " + juce::MidiMessage::getMidiNoteName(note, true, false, 3) + side;
}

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
      audio::FloatOn(id::kTail, "Tail",
                     // Finer near nothing.
                     juce::NormalisableRange<float>(-24.0f, 24.0f, 0.0f, 0.5f, true),
                     initial.tail_semitones, audio::kSemitones),
      audio::Choice(id::kKeyTrack, "Key Track", {"Off", "On"}, initial.key_track),
      // This and the other choices are in the order of their enums.
      audio::Choice(id::kHarmonicsType, "Harmonics Type", {"Triangle", "Square", "Saw"},
                    static_cast<int>(initial.overtones)),
      audio::Float(id::kHarmonics, "Harmonics Level", kShare, initial.harmonics, audio::kPercent),
      audio::Float(id::kAttack, "Attack", {0.0f, 0.1f, 0.02f}, initial.attack_s, audio::kSeconds),
      audio::Float(id::kHold, "Hold", {0.0f, 0.5f, 0.1f}, initial.hold_s, audio::kSeconds),
      audio::Float(id::kDecay, "Decay", {0.02f, 3.0f, 0.4f}, initial.decay_s, audio::kSeconds),
      audio::Float(id::kDecayCurve, "Decay Curve", kShare, initial.decay_curve, audio::kPercent),
      audio::Choice(id::kClickType, "Click Type", {"Tick", "Noise"},
                    static_cast<int>(initial.click_type)),
      audio::Float(id::kClick, "Click Level", kShare, initial.click, audio::kPercent),
      audio::FloatOn(id::kClickTone, "Click Tone", audio::Ratios(500.0f, 12000.0f),
                     initial.click_hz, audio::kHertz),
      audio::Float(id::kClickDecay, "Click Decay", {0.001f, 0.1f, 0.015f}, initial.click_s,
                   audio::kSeconds),
      audio::Choice(id::kDriveType, "Drive Type", {"Soft", "Hard", "Fold"},
                    static_cast<int>(initial.drive_type)),
      audio::Float(id::kDrive, "Drive", {0.0f, 24.0f, 12.0f}, initial.drive_db, audio::kDecibels),
      audio::Float(id::kVelocity, "Velocity", kShare, initial.velocity, audio::kPercent),
      audio::Float(id::kLevel, "Level", {audio::kSilentDb, 0.0f, -12.0f}, initial.level_db,
                   audio::kDecibels),
      audio::FloatOn(id::kDipTime, "Dip Time", DipTimes(), initial.dip_s, audio::kSeconds, 2),
      audio::Float(id::kDipStart, "Dip Start", kShare, initial.start, audio::kPercent, 2),
      audio::Float(id::kDipLevel, "Dip Level", kShare, initial.dip, audio::kPercent, 2),
      audio::Float(id::kDipRise, "Dip Rise", {0.005f, 0.5f, 0.1f}, initial.rise_s, audio::kSeconds,
                   2),
  };
}

PatchReader::PatchReader(const juce::AudioProcessorValueTreeState& state)
    : key_track_(state.getRawParameterValue(id::kKeyTrack)),
      overtones_(state.getRawParameterValue(id::kHarmonicsType)),
      click_type_(state.getRawParameterValue(id::kClickType)),
      drive_type_(state.getRawParameterValue(id::kDriveType)) {
  for (size_t i = 0; i < kDials.size(); ++i) dials_[i] = state.getRawParameterValue(kDials[i].id);
}

Patch PatchReader::Read() const {
  Patch patch;
  for (size_t i = 0; i < kDials.size(); ++i) patch.*kDials[i].value = dials_[i]->load();
  const auto choice = [](Value value) { return juce::roundToInt(value->load()); };
  patch.key_track = choice(key_track_) == 1;
  patch.overtones = static_cast<Overtones>(choice(overtones_));
  patch.click_type = static_cast<ClickType>(choice(click_type_));
  patch.drive_type = static_cast<DriveType>(choice(drive_type_));
  return patch;
}

}  // namespace moonquake
