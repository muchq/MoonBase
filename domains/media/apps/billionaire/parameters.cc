#include "domains/media/apps/billionaire/parameters.h"

#include <algorithm>

#include "domains/media/apps/billionaire/synth.h"
#include "domains/media/libs/audio/dsp/lfo.h"
#include "domains/media/libs/audio/plugin/fx.h"
#include "domains/media/libs/audio/plugin/parameters.h"

namespace billionaire {
namespace {

// Which harmonic. The lowest is half of the first.
constinit const audio::Unit kHarmonic = {[](float value, int) {
                                           const int whole = juce::roundToInt(value);
                                           return whole == 0 ? juce::String("0.5")
                                                             : juce::String(whole);
                                         },
                                         [](const juce::String& text) {
                                           const float value = text.getFloatValue();
                                           return value < 1.0f ? 0.0f : value;
                                         }};
constinit const audio::Unit kFraction = {
    [](float value, int) { return "+" + juce::String(value, 3); },
    [](const juce::String& text) { return text.getFloatValue(); }};

constinit const audio::Unit kRatioDepth = {
    [](float value, int) { return juce::String(value, 3); },
    [](const juce::String& text) { return text.getFloatValue(); }};

const audio::Unit& DepthUnit(const Route& route) {
  const auto moves = [&](const OperatorDepths& depths) {
    return std::ranges::find(depths, route.depth) != depths.end();
  };
  if (moves(kRatioDepths) || moves(kFineDepths)) return kRatioDepth;
  if (route.depth == &Depths::cutoff_octaves || route.depth == &Depths::tone_octaves)
    return audio::kOctaves;
  if (route.depth == &Depths::drive_db) return audio::kGain;
  if (route.depth == &Depths::tune_semitones) return audio::kSemitones;
  if (route.depth == &Depths::level_db) return audio::kGain;
  return audio::kShare;
}

}  // namespace

juce::AudioProcessorValueTreeState::ParameterLayout CreateParameters() {
  const Patch initial;
  constexpr audio::Range kShareRange{0.0f, 1.0f, 0.5f};
  juce::AudioProcessorValueTreeState::ParameterLayout layout;
  for (size_t i = 0; i < kOperators; ++i) {
    const auto& ids = id::kOperator[i];
    const Operator& op = initial.operators[i];
    const auto name = "Op " + juce::String(i + 1) + " ";
    const Contour& contour = op.contour;
    layout.add(
        audio::Choice(ids.wave, name + "Wave",
                      juce::StringArray(kWaves.data(), static_cast<int>(kWaves.size())),
                      static_cast<int>(op.wave)),
        audio::FloatOn(ids.coarse, name + "Ratio", {0.0f, 16.0f, 1.0f}, op.coarse, kHarmonic),
        // Finer near nothing, to detune by.
        audio::Float(ids.fine, name + "Fine", {0.0f, 1.0f, 0.1f}, op.fine, kFraction),
        audio::Float(ids.level, name + "Level", kShareRange, op.level, audio::kPercent),
        audio::Float(ids.attack, name + "Attack", {0.001f, 5.0f, 0.2f}, contour.attack_s,
                     audio::kSeconds),
        audio::Float(ids.decay, name + "Decay", {0.005f, 10.0f, 0.6f}, contour.decay_s,
                     audio::kSeconds),
        audio::Float(ids.sustain, name + "Sustain", kShareRange, contour.sustain, audio::kPercent),
        audio::Float(ids.release, name + "Release", {0.005f, 10.0f, 0.4f}, contour.release_s,
                     audio::kSeconds));
  }
  juce::StringArray algorithms;
  for (const Algorithm& algorithm : kAlgorithms) algorithms.add(algorithm.name);
  layout.add(
      audio::Choice(id::kAlgorithm, "Algorithm", algorithms, initial.algorithm),
      audio::Float(id::kFeedback, "Feedback", kShareRange, initial.feedback, audio::kPercent),
      audio::Float(id::kTune, "Tune", {-12.0f, 12.0f, 0.0f}, initial.tune_semitones,
                   audio::kSemitones),
      audio::Choice(id::kVoiceMode, "Voice Mode", {"Poly", "Mono", "Legato"},
                    static_cast<int>(initial.voice_mode), 2),
      audio::Float(id::kGlide, "Glide", {0.0f, 1.0f, 0.2f}, initial.glide_s, audio::kSeconds),
      audio::Float(id::kVelocity, "Velocity", kShareRange, initial.velocity, audio::kPercent),
      audio::Choice(id::kFilterType, "Filter Type",
                    {"Off", "Low-pass", "High-pass", "Band-pass", "Notches"},
                    static_cast<int>(initial.filter)),
      audio::Choice(id::kFilterSlope, "Filter Slope", {"12 dB/oct", "24 dB/oct"},
                    static_cast<int>(initial.slope)),
      audio::FloatOn(id::kCutoff, "Cutoff", audio::Ratios(20.0f, 20000.0f), initial.cutoff_hz,
                     audio::kHertz),
      audio::Float(id::kResonance, "Resonance", kShareRange, initial.resonance, audio::kPercent),
      audio::Float(id::kDrive, "Filter Drive", {0.0f, kDeepestDrive, 12.0f}, initial.drive_db,
                   audio::kGain),
      audio::Float(id::kKeyTrack, "Filter Key Track", kShareRange, initial.key_track,
                   audio::kPercent),
      audio::Float(id::kDistortion, "Distortion Drive", kShareRange, initial.distortion,
                   audio::kPercent),
      audio::FloatOn(id::kTone, "Distortion Tone", audio::Ratios(20.0f, 20000.0f), initial.tone_hz,
                     audio::kHertz),
      audio::Choice(id::kCleanSub, "Clean Sub", {"Off", "On"}, initial.clean_sub ? 1 : 0),
      audio::Float(id::kLevel, "Level", {audio::kSilentDb, 0.0f, -12.0f},
                   juce::Decibels::gainToDecibels(initial.level), audio::kDecibels),
      audio::Float(id::kSpread, "Spread", kShareRange, initial.spread, audio::kPercent));
  for (size_t i = 0; i < kSources.size(); ++i) {
    const auto& ids = id::kSwing[i];
    const Swing& swing = initial.swings[i];
    const juce::String name = kSources[i].name;
    layout.add(audio::Choice(ids.shape, name + " Shape",
                             juce::StringArray(audio::kLfoShapes.data(),
                                               static_cast<int>(audio::kLfoShapes.size())),
                             static_cast<int>(swing.shape)),
               audio::Sync(ids.sync, name + " Sync", swing.sync, 1),
               audio::FloatOn(ids.rate, name + " Rate", audio::Ratios(0.05f, 20.0f), swing.hz,
                              audio::kSlowHertz),
               audio::Choice(ids.run, name + " Run",
                             juce::StringArray(audio::kLfoRuns.data(),
                                               static_cast<int>(audio::kLfoRuns.size())),
                             static_cast<int>(swing.run)));
  }
  audio::AddDepths<kSources, kRoutes>(layout, initial, DepthUnit);
  audio::AddFx(layout, 3);
  return layout;
}

PatchReader::PatchReader(const juce::AudioProcessorValueTreeState& state)
    : algorithm_(state.getRawParameterValue(id::kAlgorithm)),
      voice_mode_(state.getRawParameterValue(id::kVoiceMode)),
      filter_(state.getRawParameterValue(id::kFilterType)),
      slope_(state.getRawParameterValue(id::kFilterSlope)),
      clean_sub_(state.getRawParameterValue(id::kCleanSub)),
      level_(state.getRawParameterValue(id::kLevel)),
      controls_{{state.getRawParameterValue(id::kFeedback), &Patch::feedback},
                {state.getRawParameterValue(id::kTune), &Patch::tune_semitones},
                {state.getRawParameterValue(id::kGlide), &Patch::glide_s},
                {state.getRawParameterValue(id::kVelocity), &Patch::velocity},
                {state.getRawParameterValue(id::kCutoff), &Patch::cutoff_hz},
                {state.getRawParameterValue(id::kResonance), &Patch::resonance},
                {state.getRawParameterValue(id::kDrive), &Patch::drive_db},
                {state.getRawParameterValue(id::kKeyTrack), &Patch::key_track},
                {state.getRawParameterValue(id::kDistortion), &Patch::distortion},
                {state.getRawParameterValue(id::kTone), &Patch::tone_hz},
                {state.getRawParameterValue(id::kSpread), &Patch::spread}},
      depths_(state) {
  for (size_t i = 0; i < kOperators; ++i) {
    const auto& ids = id::kOperator[i];
    waves_[i] = state.getRawParameterValue(ids.wave);
    operators_[i] = {{state.getRawParameterValue(ids.coarse), &Operator::coarse},
                     {state.getRawParameterValue(ids.fine), &Operator::fine},
                     {state.getRawParameterValue(ids.level), &Operator::level}};
    contours_[i] = {{state.getRawParameterValue(ids.attack), &Contour::attack_s},
                    {state.getRawParameterValue(ids.decay), &Contour::decay_s},
                    {state.getRawParameterValue(ids.sustain), &Contour::sustain},
                    {state.getRawParameterValue(ids.release), &Contour::release_s}};
  }
  for (size_t i = 0; i < swings_.size(); ++i)
    swings_[i] = {state.getRawParameterValue(id::kSwing[i].shape),
                  state.getRawParameterValue(id::kSwing[i].sync),
                  state.getRawParameterValue(id::kSwing[i].rate),
                  state.getRawParameterValue(id::kSwing[i].run)};
}

Patch PatchReader::Read() const {
  const auto choice = [](Value value) { return juce::roundToInt(value->load()); };
  Patch patch;
  patch.algorithm = choice(algorithm_);
  patch.voice_mode = static_cast<VoiceMode>(choice(voice_mode_));
  patch.filter = static_cast<FilterChoice>(choice(filter_));
  patch.clean_sub = choice(clean_sub_) != 0;
  patch.slope = static_cast<FilterSlope>(choice(slope_));
  for (size_t i = 0; i < swings_.size(); ++i) {
    const auto& [shape, sync, rate, run] = swings_[i];
    patch.swings[i] = {rate->load(), static_cast<LfoShape>(choice(shape)), choice(sync),
                       static_cast<LfoRun>(choice(run))};
  }
  patch.level = juce::Decibels::decibelsToGain(level_->load(), audio::kSilentDb);
  for (const auto& [value, control] : controls_) patch.*control = value->load();
  for (size_t i = 0; i < kOperators; ++i) {
    patch.operators[i].wave = static_cast<Wave>(choice(waves_[i]));
    for (const auto& [value, control] : operators_[i]) patch.operators[i].*control = value->load();
    for (const auto& [value, stage] : contours_[i])
      patch.operators[i].contour.*stage = value->load();
  }
  depths_.Read(patch);
  return patch;
}

}  // namespace billionaire
