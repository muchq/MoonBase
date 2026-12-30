#include "domains/media/apps/polymoon/parameters.h"

#include "domains/media/libs/audio/dsp/lfo.h"
#include "domains/media/libs/audio/plugin/fx.h"
#include "domains/media/libs/audio/plugin/parameters.h"

namespace polymoon {
namespace {

const audio::Unit& DepthUnit(const Route& route) {
  if (route.depth == &Depths::tune_semitones || route.depth == &Depths::interval_semitones)
    return audio::kSemitones;
  if (route.depth == &Depths::cutoff_octaves) return audio::kOctaves;
  if (route.depth == &Depths::level_db) return audio::kGain;
  return audio::kShare;
}

}  // namespace

juce::AudioProcessorValueTreeState::ParameterLayout CreateParameters() {
  const Patch initial;
  const juce::StringArray waves{"Saw", "Pulse", "Triangle"};  // In the order of the Wave enum.
  constexpr audio::Range kShareRange{0.0f, 1.0f, 0.5f};
  juce::AudioProcessorValueTreeState::ParameterLayout layout{
      audio::Choice(id::kWave, "Osc 1 Wave", waves, static_cast<int>(initial.wave)),
      audio::Float(id::kFirstLevel, "Osc 1 Level", kShareRange, initial.first_level,
                   audio::kPercent),
      audio::Choice(id::kSecondWave, "Osc 2 Wave", waves, static_cast<int>(initial.second_wave)),
      audio::FloatOn(id::kInterval, "Osc 2 Interval",
                     // Finer near nothing, to detune by.
                     juce::NormalisableRange<float>(-24.0f, 24.0f, 0.0f, 0.4f, true),
                     initial.interval_semitones, audio::kSemitones),
      audio::Float(id::kSecondLevel, "Osc 2 Level", kShareRange, initial.second_level,
                   audio::kPercent),
      audio::Float(id::kNoiseLevel, "Noise Level", kShareRange, initial.noise_level,
                   audio::kPercent, 6),
      audio::Float(id::kTune, "Tune", {-12.0f, 12.0f, 0.0f}, initial.tune_semitones,
                   audio::kSemitones),
      audio::UnisonOf(id::kUnison, initial.unison, 4),
      audio::Float(id::kDetune, "Detune", {0.0f, 100.0f, 20.0f}, initial.detune_cents,
                   audio::kCents, 4),
      audio::Float(id::kWidth, "Pulse Width", {0.5f, 0.95f, 0.725f}, initial.pulse_width,
                   audio::kPercent),
      audio::Float(id::kGlide, "Glide", {0.0f, 1.0f, 0.2f}, initial.glide_s, audio::kSeconds),
      // Both in the order of their enums.
      audio::Choice(id::kFilterType, "Filter Type", {"Low-pass", "High-pass", "Band-pass", "Notch"},
                    static_cast<int>(initial.filter_type)),
      audio::Choice(id::kFilterSlope, "Filter Slope", {"12 dB/oct", "24 dB/oct", "48 dB/oct"},
                    static_cast<int>(initial.filter_slope)),
      audio::FloatOn(id::kCutoff, "Cutoff", audio::Ratios(20.0f, 20000.0f), initial.cutoff_hz,
                     audio::kHertz),
      audio::Float(id::kResonance, "Resonance", kShareRange, initial.resonance, audio::kPercent),
      audio::Float(id::kKeyTrack, "Filter Key Track", kShareRange, initial.key_track,
                   audio::kPercent),
      audio::Float(id::kDrive, "Filter Drive", {0.0f, 24.0f, 12.0f}, initial.drive_db,
                   audio::kDecibels),
      audio::FloatOn(id::kRate, "Rate", audio::Ratios(0.05f, 20.0f), initial.lfo_hz,
                     audio::kSlowHertz),
      audio::Choice(
          id::kShape, "LFO Shape",
          juce::StringArray(audio::kLfoShapes.data(), static_cast<int>(audio::kLfoShapes.size())),
          static_cast<int>(initial.lfo_shape)),
      audio::Sync(id::kSync, "LFO Sync", initial.lfo_sync, 3),
      audio::Float(id::kLevel, "Level", {audio::kSilentDb, 0.0f, -12.0f},
                   juce::Decibels::gainToDecibels(initial.level), audio::kDecibels),
      audio::Float(id::kSpread, "Spread", kShareRange, initial.spread, audio::kPercent),
      audio::Float(id::kStereo, "Stereo", kShareRange, initial.stereo, audio::kPercent, 2),
      audio::Float(id::kVelocity, "Velocity", kShareRange, initial.velocity, audio::kPercent),
      audio::Choice(id::kRetrigger, "Retrigger", {"Off", "On"}, initial.retrigger, 5),
  };
  const auto add = [&](const juce::String& name, const Contour& contour, const char* attack,
                       const char* decay, const char* sustain, const char* release) {
    layout.add(
        audio::Float(attack, name + " Attack", {0.001f, 5.0f, 0.2f}, contour.attack_s,
                     audio::kSeconds),
        audio::Float(decay, name + " Decay", {0.005f, 5.0f, 0.4f}, contour.decay_s,
                     audio::kSeconds),
        audio::Float(sustain, name + " Sustain", kShareRange, contour.sustain, audio::kPercent),
        audio::Float(release, name + " Release", {0.005f, 5.0f, 0.4f}, contour.release_s,
                     audio::kSeconds));
  };
  add(kEnvelope.name, initial.loudness, id::kAttack, id::kDecay, id::kSustain, id::kRelease);
  add(kSecondEnvelope.name, initial.second, id::kSecondAttack, id::kSecondDecay, id::kSecondSustain,
      id::kSecondRelease);
  audio::AddDepths<kSources, kRoutes>(layout, initial, DepthUnit);
  audio::AddFx(layout, 8);
  return layout;
}

PatchReader::PatchReader(const juce::AudioProcessorValueTreeState& state)
    : wave_(state.getRawParameterValue(id::kWave)),
      second_wave_(state.getRawParameterValue(id::kSecondWave)),
      unison_(state.getRawParameterValue(id::kUnison)),
      filter_type_(state.getRawParameterValue(id::kFilterType)),
      filter_slope_(state.getRawParameterValue(id::kFilterSlope)),
      shape_(state.getRawParameterValue(id::kShape)),
      sync_(state.getRawParameterValue(id::kSync)),
      retrigger_(state.getRawParameterValue(id::kRetrigger)),
      level_(state.getRawParameterValue(id::kLevel)),
      controls_{{{state.getRawParameterValue(id::kFirstLevel), &Patch::first_level},
                 {state.getRawParameterValue(id::kInterval), &Patch::interval_semitones},
                 {state.getRawParameterValue(id::kSecondLevel), &Patch::second_level},
                 {state.getRawParameterValue(id::kNoiseLevel), &Patch::noise_level},
                 {state.getRawParameterValue(id::kTune), &Patch::tune_semitones},
                 {state.getRawParameterValue(id::kDetune), &Patch::detune_cents},
                 {state.getRawParameterValue(id::kWidth), &Patch::pulse_width},
                 {state.getRawParameterValue(id::kGlide), &Patch::glide_s},
                 {state.getRawParameterValue(id::kCutoff), &Patch::cutoff_hz},
                 {state.getRawParameterValue(id::kResonance), &Patch::resonance},
                 {state.getRawParameterValue(id::kKeyTrack), &Patch::key_track},
                 {state.getRawParameterValue(id::kDrive), &Patch::drive_db},
                 {state.getRawParameterValue(id::kRate), &Patch::lfo_hz},
                 {state.getRawParameterValue(id::kSpread), &Patch::spread},
                 {state.getRawParameterValue(id::kStereo), &Patch::stereo},
                 {state.getRawParameterValue(id::kVelocity), &Patch::velocity}}},
      loudness_{{{state.getRawParameterValue(id::kAttack), &Contour::attack_s},
                 {state.getRawParameterValue(id::kDecay), &Contour::decay_s},
                 {state.getRawParameterValue(id::kSustain), &Contour::sustain},
                 {state.getRawParameterValue(id::kRelease), &Contour::release_s}}},
      second_{{{state.getRawParameterValue(id::kSecondAttack), &Contour::attack_s},
               {state.getRawParameterValue(id::kSecondDecay), &Contour::decay_s},
               {state.getRawParameterValue(id::kSecondSustain), &Contour::sustain},
               {state.getRawParameterValue(id::kSecondRelease), &Contour::release_s}}},
      depths_(state) {}

Patch PatchReader::Read() const {
  const auto choice = [](Value value) { return juce::roundToInt(value->load()); };
  Patch patch;
  patch.wave = static_cast<Wave>(choice(wave_));
  patch.second_wave = static_cast<Wave>(choice(second_wave_));
  patch.unison = choice(unison_) + 1;
  patch.filter_type = static_cast<FilterType>(choice(filter_type_));
  patch.filter_slope = static_cast<FilterSlope>(choice(filter_slope_));
  patch.lfo_shape = static_cast<LfoShape>(choice(shape_));
  patch.lfo_sync = choice(sync_);
  patch.retrigger = choice(retrigger_) == 1;
  patch.level = juce::Decibels::decibelsToGain(level_->load(), audio::kSilentDb);
  for (const auto& [value, control] : controls_) patch.*control = value->load();
  for (const auto& [value, stage] : loudness_) patch.loudness.*stage = value->load();
  for (const auto& [value, stage] : second_) patch.second.*stage = value->load();
  depths_.Read(patch);
  return patch;
}

}  // namespace polymoon
