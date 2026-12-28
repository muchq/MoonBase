#include "domains/media/apps/fullmoon/parameters.h"

#include "domains/media/libs/audio/plugin/parameters.h"

namespace fullmoon {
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

const audio::Unit& DepthUnit(const Route& route) {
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
      audio::Float(id::kGlide, "Glide", {0.0f, 1.0f, 0.2f}, initial.glide_s, audio::kSeconds),
      audio::Float(id::kVelocity, "Velocity", kShareRange, initial.velocity, audio::kPercent),
      audio::FloatOn(id::kRate, "Rate", audio::Ratios(0.05f, 20.0f), initial.lfo_hz,
                     audio::kSlowHertz),
      audio::Choice(id::kShape, "LFO Shape",
                    {"Triangle", "Square", "Saw Up", "Saw Down", "Sample & Hold"},
                    static_cast<int>(initial.lfo_shape)),
      audio::Sync(id::kSync, initial.lfo_sync, 1),
      audio::Float(id::kLevel, "Level", {audio::kSilentDb, 0.0f, -12.0f},
                   juce::Decibels::gainToDecibels(initial.level), audio::kDecibels),
      audio::Float(id::kSpread, "Spread", kShareRange, initial.spread, audio::kPercent));
  audio::AddDepths<kSources, kRoutes>(layout, initial, DepthUnit);
  return layout;
}

PatchReader::PatchReader(const juce::AudioProcessorValueTreeState& state)
    : algorithm_(state.getRawParameterValue(id::kAlgorithm)),
      shape_(state.getRawParameterValue(id::kShape)),
      sync_(state.getRawParameterValue(id::kSync)),
      level_(state.getRawParameterValue(id::kLevel)),
      controls_{{state.getRawParameterValue(id::kFeedback), &Patch::feedback},
                {state.getRawParameterValue(id::kTune), &Patch::tune_semitones},
                {state.getRawParameterValue(id::kGlide), &Patch::glide_s},
                {state.getRawParameterValue(id::kVelocity), &Patch::velocity},
                {state.getRawParameterValue(id::kRate), &Patch::lfo_hz},
                {state.getRawParameterValue(id::kSpread), &Patch::spread}},
      depths_(state) {
  for (size_t i = 0; i < kOperators; ++i) {
    const auto& ids = id::kOperator[i];
    operators_[i] = {{state.getRawParameterValue(ids.coarse), &Operator::coarse},
                     {state.getRawParameterValue(ids.fine), &Operator::fine},
                     {state.getRawParameterValue(ids.level), &Operator::level}};
    contours_[i] = {{state.getRawParameterValue(ids.attack), &Contour::attack_s},
                    {state.getRawParameterValue(ids.decay), &Contour::decay_s},
                    {state.getRawParameterValue(ids.sustain), &Contour::sustain},
                    {state.getRawParameterValue(ids.release), &Contour::release_s}};
  }
}

Patch PatchReader::Read() const {
  const auto choice = [](Value value) { return juce::roundToInt(value->load()); };
  Patch patch;
  patch.algorithm = choice(algorithm_);
  patch.lfo_shape = static_cast<LfoShape>(choice(shape_));
  patch.lfo_sync = choice(sync_);
  patch.level = juce::Decibels::decibelsToGain(level_->load(), audio::kSilentDb);
  for (const auto& [value, control] : controls_) patch.*control = value->load();
  for (size_t i = 0; i < kOperators; ++i) {
    for (const auto& [value, control] : operators_[i]) patch.operators[i].*control = value->load();
    for (const auto& [value, stage] : contours_[i])
      patch.operators[i].contour.*stage = value->load();
  }
  depths_.Read(patch);
  return patch;
}

}  // namespace fullmoon
