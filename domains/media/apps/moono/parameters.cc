#include "domains/media/apps/moono/parameters.h"

#include "domains/media/libs/audio/dsp/lfo.h"
#include "domains/media/libs/audio/plugin/depths.h"
#include "domains/media/libs/audio/plugin/fx.h"
#include "domains/media/libs/audio/plugin/parameters.h"

namespace moono {
namespace {

// The sub's shapes, in the order of its choices.
constexpr std::array kSubWaves{Wave::kPulse, Wave::kTriangle, Wave::kSine};

using Stages = std::array<const char*, 4>;  // Attack, decay, sustain and release.

const audio::Unit& DepthUnit(const Route& route) {
  if (route.depth == &Depths::tune_semitones) return audio::kSemitones;
  if (route.depth == &Depths::cutoff_octaves) return audio::kOctaves;
  if (route.depth == &Depths::level_db) return audio::kGain;
  return audio::kShare;
}

}  // namespace

juce::AudioProcessorValueTreeState::ParameterLayout CreateParameters() {
  const Patch initial;
  juce::AudioProcessorValueTreeState::ParameterLayout layout{
      // In the order of the Wave enum.
      audio::Choice(id::kWave, "Wave", {"Saw", "Pulse", "Triangle"},
                    static_cast<int>(initial.wave)),
      audio::Float(id::kTune, "Tune", {-12.0f, 12.0f, 0.0f}, initial.tune_semitones,
                   audio::kSemitones),
      audio::UnisonOf(id::kUnison, initial.unison, 8),
      audio::Float(id::kDetune, "Detune", {0.0f, 100.0f, 20.0f}, initial.detune_cents,
                   audio::kCents, 8),
      audio::Float(id::kWidth, "Pulse Width", {0.5f, 0.95f, 0.725f}, initial.pulse_width,
                   audio::kPercent),
      audio::Choice(id::kSubShape, "Sub Shape", {"Square", "Triangle", "Sine"}, 0, 2),
      audio::Choice(id::kSubOctave, "Sub Octave", {"-1 oct", "-2 oct"}, initial.sub_octave - 1, 2),
      audio::Float(id::kSubLevel, "Sub Level", {0.0f, 1.0f, 0.5f}, initial.sub_level,
                   audio::kPercent, 2),
      audio::Float(id::kNoiseLevel, "Noise Level", {0.0f, 1.0f, 0.5f}, initial.noise_level,
                   audio::kPercent, 9),
      audio::Float(id::kGlide, "Glide Time", {0.0f, 1.0f, 0.2f}, initial.glide_s, audio::kSeconds),
      audio::Choice(id::kGlideMode, "Glide Mode", {"Legato", "Always"}, initial.glide_always, 2),
      // Both in the order of their enums.
      audio::Choice(id::kFilterType, "Filter Type", {"Low-pass", "High-pass", "Band-pass", "Notch"},
                    static_cast<int>(initial.filter_type), 4),
      audio::Choice(id::kFilterSlope, "Filter Slope", {"12 dB/oct", "24 dB/oct", "48 dB/oct"},
                    static_cast<int>(initial.filter_slope), 4),
      audio::FloatOn(id::kCutoff, "Cutoff", audio::Ratios(20.0f, 20000.0f), initial.cutoff_hz,
                     audio::kHertz),
      audio::Float(id::kResonance, "Resonance", {0.0f, 1.0f, 0.5f}, initial.resonance,
                   audio::kPercent),
      audio::Float(id::kKeyTrack, "Filter Key Track", {0.0f, 1.0f, 0.5f}, initial.key_track,
                   audio::kPercent, 4),
      audio::Float(id::kDrive, "Filter Drive", {0.0f, 24.0f, 12.0f}, initial.drive_db,
                   audio::kDecibels, 4),
      audio::FloatOn(id::kRate, "Rate", audio::Ratios(0.05f, 20.0f), initial.lfo_hz,
                     audio::kSlowHertz),
      audio::Choice(
          id::kShape, "LFO Shape",
          juce::StringArray(audio::kLfoShapes.data(), static_cast<int>(audio::kLfoShapes.size())),
          static_cast<int>(initial.lfo_shape), 3),
      audio::Sync(id::kSync, "LFO Sync", initial.lfo_sync, 5),
  };
  const auto add = [&](const juce::String& name, const Stages& ids,
                       const audio::Envelope::Settings& settings, int version) {
    layout.add(audio::Float(ids[0], name + " Attack", {0.001f, 5.0f, 0.2f}, settings.attack_s,
                            audio::kSeconds, version),
               audio::Float(ids[1], name + " Decay", {0.005f, 5.0f, 0.4f}, settings.decay_s,
                            audio::kSeconds, version),
               audio::Float(ids[2], name + " Sustain", {0.0f, 1.0f, 0.5f}, settings.sustain,
                            audio::kPercent, version),
               audio::Float(ids[3], name + " Release", {0.005f, 5.0f, 0.4f}, settings.release_s,
                            audio::kSeconds, version));
  };
  add(kEnvelope.name, {id::kAttack, id::kDecay, id::kSustain, id::kRelease},
      {initial.attack_s, initial.decay_s, initial.sustain, initial.release_s}, 1);
  add(kSecondEnvelope.name,
      {id::kSecondAttack, id::kSecondDecay, id::kSecondSustain, id::kSecondRelease}, initial.second,
      kSecondEnvelope.version);
  layout.add(audio::Choice(id::kRetrigger, "Retrigger", {"Off", "On"}, initial.retrigger, 6),
             audio::Float(id::kLevel, "Level", {audio::kSilentDb, 0.0f, -12.0f},
                          juce::Decibels::gainToDecibels(initial.level), audio::kDecibels));
  audio::AddDepths<kSources, kRoutes>(layout, initial, DepthUnit);
  audio::AddFx(layout, 11);
  return layout;
}

PatchReader::PatchReader(const juce::AudioProcessorValueTreeState& state)
    : wave_(state.getRawParameterValue(id::kWave)),
      unison_(state.getRawParameterValue(id::kUnison)),
      sub_shape_(state.getRawParameterValue(id::kSubShape)),
      sub_octave_(state.getRawParameterValue(id::kSubOctave)),
      glide_mode_(state.getRawParameterValue(id::kGlideMode)),
      retrigger_(state.getRawParameterValue(id::kRetrigger)),
      filter_type_(state.getRawParameterValue(id::kFilterType)),
      filter_slope_(state.getRawParameterValue(id::kFilterSlope)),
      shape_(state.getRawParameterValue(id::kShape)),
      sync_(state.getRawParameterValue(id::kSync)),
      level_(state.getRawParameterValue(id::kLevel)),
      controls_{{{state.getRawParameterValue(id::kTune), &Patch::tune_semitones},
                 {state.getRawParameterValue(id::kDetune), &Patch::detune_cents},
                 {state.getRawParameterValue(id::kWidth), &Patch::pulse_width},
                 {state.getRawParameterValue(id::kSubLevel), &Patch::sub_level},
                 {state.getRawParameterValue(id::kNoiseLevel), &Patch::noise_level},
                 {state.getRawParameterValue(id::kGlide), &Patch::glide_s},
                 {state.getRawParameterValue(id::kCutoff), &Patch::cutoff_hz},
                 {state.getRawParameterValue(id::kResonance), &Patch::resonance},
                 {state.getRawParameterValue(id::kKeyTrack), &Patch::key_track},
                 {state.getRawParameterValue(id::kDrive), &Patch::drive_db},
                 {state.getRawParameterValue(id::kAttack), &Patch::attack_s},
                 {state.getRawParameterValue(id::kDecay), &Patch::decay_s},
                 {state.getRawParameterValue(id::kSustain), &Patch::sustain},
                 {state.getRawParameterValue(id::kRelease), &Patch::release_s},
                 {state.getRawParameterValue(id::kRate), &Patch::lfo_hz}}},
      second_{
          {{state.getRawParameterValue(id::kSecondAttack), &audio::Envelope::Settings::attack_s},
           {state.getRawParameterValue(id::kSecondDecay), &audio::Envelope::Settings::decay_s},
           {state.getRawParameterValue(id::kSecondSustain), &audio::Envelope::Settings::sustain},
           {state.getRawParameterValue(id::kSecondRelease),
            &audio::Envelope::Settings::release_s}}},
      depths_(state) {}

Patch PatchReader::Read() const {
  const auto choice = [](Value value) { return juce::roundToInt(value->load()); };
  Patch patch{.wave = static_cast<Wave>(choice(wave_)),
              .unison = choice(unison_) + 1,
              .sub_wave = kSubWaves[static_cast<size_t>(choice(sub_shape_))],
              .sub_octave = choice(sub_octave_) + 1,
              .glide_always = choice(glide_mode_) == 1,
              .filter_type = static_cast<FilterType>(choice(filter_type_)),
              .filter_slope = static_cast<FilterSlope>(choice(filter_slope_)),
              .retrigger = choice(retrigger_) == 1,
              .level = juce::Decibels::decibelsToGain(level_->load(), audio::kSilentDb),
              .lfo_shape = static_cast<LfoShape>(choice(shape_)),
              .lfo_sync = choice(sync_)};
  for (const auto& [value, control] : controls_) patch.*control = value->load();
  for (const auto& [value, stage] : second_) patch.second.*stage = value->load();
  depths_.Read(patch);
  return patch;
}

}  // namespace moono
