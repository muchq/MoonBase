#include "domains/media/apps/moono/parameters.h"

#include <cmath>
#include <memory>

namespace moono {
namespace {

constexpr float kLevelFloorDb = -60.0f;

// The sub's shapes, in the order of its choices.
constexpr std::array kSubWaves{Wave::kPulse, Wave::kTriangle, Wave::kSine};

// How a value reads in the editor and the host, and how typed text reads back.
struct Unit {
  juce::String (*format)(float value, int max_length);
  float (*parse)(const juce::String& text);
};

constexpr Unit kSeconds = {
    [](float s, int) {
      const int ms = juce::roundToInt(s * 1000.0f);
      return ms < 1000 ? juce::String(ms) + " ms" : juce::String(s, 2) + " s";
    },
    [](const juce::String& text) {
      const bool seconds = text.containsIgnoreCase("s") && !text.containsIgnoreCase("ms");
      return text.getFloatValue() / (seconds ? 1.0f : 1000.0f);
    }};

constexpr Unit kHertz = {
    [](float hz, int) {
      const int whole = juce::roundToInt(hz);
      return whole < 1000 ? juce::String(whole) + " Hz" : juce::String(hz / 1000.0f, 2) + " kHz";
    },
    [](const juce::String& text) {
      return text.getFloatValue() * (text.containsIgnoreCase("k") ? 1000.0f : 1.0f);
    }};

constexpr Unit kPercent = {
    [](float value, int) { return juce::String(juce::roundToInt(value * 100.0f)) + "%"; },
    [](const juce::String& text) { return text.getFloatValue() / 100.0f; }};

// A signed amount to two places, never "-0.00".
juce::String Signed(float value) {
  const float rounded = std::round(value * 100.0f) / 100.0f;
  return rounded == 0.0f ? "0.00" : (rounded > 0.0f ? "+" : "") + juce::String(rounded, 2);
}

float Number(const juce::String& text) { return text.getFloatValue(); }

constexpr Unit kSemitones = {[](float value, int) { return Signed(value) + " st"; }, Number};
constexpr Unit kOctaves = {[](float value, int) { return Signed(value) + " oct"; }, Number};
constexpr Unit kGain = {[](float value, int) { return Signed(value) + " dB"; }, Number};
constexpr Unit kShare = {[](float value, int) {
                           const int percent = juce::roundToInt(value * 100.0f);
                           return (percent > 0 ? "+" : "") + juce::String(percent) + "%";
                         },
                         [](const juce::String& text) { return text.getFloatValue() / 100.0f; }};
constexpr Unit kLfoRate = {[](float hz, int) { return juce::String(hz, 2) + " Hz"; }, Number};

constexpr Unit kDecibels = {
    [](float db, int) {
      return db <= kLevelFloorDb ? juce::String("Off") : juce::String(db, 1) + " dB";
    },
    [](const juce::String& text) {
      return text.containsIgnoreCase("off") ? kLevelFloorDb : text.getFloatValue();
    }};

struct Range {
  float low;
  float high;
  float centre;  // The value at twelve o'clock.
};

std::unique_ptr<juce::RangedAudioParameter> Float(const juce::String& id, const juce::String& name,
                                                  const juce::NormalisableRange<float>& scale,
                                                  float initial, const Unit& unit,
                                                  int version = 1) {
  return std::make_unique<juce::AudioParameterFloat>(juce::ParameterID(id, version), name, scale,
                                                     initial,
                                                     juce::AudioParameterFloatAttributes()
                                                         .withStringFromValueFunction(unit.format)
                                                         .withValueFromStringFunction(unit.parse));
}

std::unique_ptr<juce::RangedAudioParameter> Float(const char* id, const char* name, Range range,
                                                  float initial, const Unit& unit,
                                                  int version = 1) {
  juce::NormalisableRange<float> scale(range.low, range.high);
  scale.setSkewForCentre(range.centre);
  return Float(id, name, scale, initial, unit, version);
}

std::unique_ptr<juce::RangedAudioParameter> Choice(const char* id, const char* name,
                                                   const juce::StringArray& choices, int initial,
                                                   int version = 1) {
  return std::make_unique<juce::AudioParameterChoice>(juce::ParameterID(id, version), name, choices,
                                                      initial);
}

// Equal steps for equal ratios, so that an octave is as wide anywhere.
juce::NormalisableRange<float> Ratios(float low, float high) {
  return {low, high,
          [](float from, float to, float along) { return from * std::pow(to / from, along); },
          [](float from, float to, float value) {
            return std::log(value / from) / std::log(to / from);
          }};
}

const Unit& DepthUnit(const Route& route) {
  if (route.depth == &Depths::tune_semitones) return kSemitones;
  if (route.depth == &Depths::cutoff_octaves) return kOctaves;
  if (route.depth == &Depths::level_db) return kGain;
  return kShare;
}

}  // namespace

juce::AudioProcessorValueTreeState::ParameterLayout CreateParameters() {
  const Patch initial;
  juce::AudioProcessorValueTreeState::ParameterLayout layout{
      // In the order of the Wave enum.
      Choice(id::kWave, "Wave", {"Saw", "Pulse", "Triangle"}, static_cast<int>(initial.wave)),
      Float(id::kTune, "Tune", {-12.0f, 12.0f, 0.0f}, initial.tune_semitones, kSemitones),
      Float(id::kWidth, "Width", {0.5f, 0.95f, 0.725f}, initial.pulse_width, kPercent),
      Choice(id::kSubShape, "Sub Shape", {"Square", "Triangle", "Sine"}, 0, 2),
      Choice(id::kSubOctave, "Sub Octave", {"-1 oct", "-2 oct"}, initial.sub_octave - 1, 2),
      Float(id::kSubLevel, "Sub Level", {0.0f, 1.0f, 0.5f}, initial.sub_level, kPercent, 2),
      Float(id::kGlide, "Glide Time", {0.0f, 1.0f, 0.2f}, initial.glide_s, kSeconds),
      Choice(id::kGlideMode, "Glide Mode", {"Legato", "Always"}, initial.glide_always, 2),
      Float(id::kCutoff, "Cutoff", Ratios(20.0f, 20000.0f), initial.cutoff_hz, kHertz),
      Float(id::kResonance, "Resonance", {0.0f, 1.0f, 0.5f}, initial.resonance, kPercent),
      Float(id::kRate, "Rate", Ratios(0.05f, 20.0f), initial.lfo_hz, kLfoRate),
      Choice(id::kShape, "LFO Shape", {"Triangle", "Square", "Saw Up", "Saw Down", "Sample & Hold"},
             static_cast<int>(initial.lfo_shape), 3),
      Float(id::kAttack, "Attack", {0.001f, 5.0f, 0.2f}, initial.attack_s, kSeconds),
      Float(id::kDecay, "Decay", {0.005f, 5.0f, 0.4f}, initial.decay_s, kSeconds),
      Float(id::kSustain, "Sustain", {0.0f, 1.0f, 0.5f}, initial.sustain, kPercent),
      Float(id::kRelease, "Release", {0.005f, 5.0f, 0.4f}, initial.release_s, kSeconds),
      Float(id::kLevel, "Level", {kLevelFloorDb, 0.0f, -12.0f},
            juce::Decibels::gainToDecibels(initial.level), kDecibels),
  };
  for (const Source& source : kSources)
    for (const Route& route : kRoutes)
      layout.add(Float(route.ids[source.index], juce::String(source.name) + " to " + route.name,
                       // Finer near nothing, for a light vibrato.
                       juce::NormalisableRange<float>(-route.span, route.span, 0.0f, 0.5f, true),
                       initial.*source.depths.*route.depth, DepthUnit(route), route.version));
  return layout;
}

PatchReader::PatchReader(const juce::AudioProcessorValueTreeState& state)
    : wave_(state.getRawParameterValue(id::kWave)),
      sub_shape_(state.getRawParameterValue(id::kSubShape)),
      sub_octave_(state.getRawParameterValue(id::kSubOctave)),
      glide_mode_(state.getRawParameterValue(id::kGlideMode)),
      shape_(state.getRawParameterValue(id::kShape)),
      level_(state.getRawParameterValue(id::kLevel)),
      controls_{{{state.getRawParameterValue(id::kTune), &Patch::tune_semitones},
                 {state.getRawParameterValue(id::kWidth), &Patch::pulse_width},
                 {state.getRawParameterValue(id::kSubLevel), &Patch::sub_level},
                 {state.getRawParameterValue(id::kGlide), &Patch::glide_s},
                 {state.getRawParameterValue(id::kCutoff), &Patch::cutoff_hz},
                 {state.getRawParameterValue(id::kResonance), &Patch::resonance},
                 {state.getRawParameterValue(id::kAttack), &Patch::attack_s},
                 {state.getRawParameterValue(id::kDecay), &Patch::decay_s},
                 {state.getRawParameterValue(id::kSustain), &Patch::sustain},
                 {state.getRawParameterValue(id::kRelease), &Patch::release_s},
                 {state.getRawParameterValue(id::kRate), &Patch::lfo_hz}}} {
  for (const Source& source : kSources)
    for (size_t i = 0; i < kRoutes.size(); ++i)
      depths_[source.index][i] = state.getRawParameterValue(kRoutes[i].ids[source.index]);
}

Patch PatchReader::Read() const {
  const auto choice = [](Value value) { return juce::roundToInt(value->load()); };
  Patch patch{.wave = static_cast<Wave>(choice(wave_)),
              .sub_wave = kSubWaves[static_cast<size_t>(choice(sub_shape_))],
              .sub_octave = choice(sub_octave_) + 1,
              .glide_always = choice(glide_mode_) == 1,
              .level = juce::Decibels::decibelsToGain(level_->load(), kLevelFloorDb),
              .lfo_shape = static_cast<LfoShape>(choice(shape_))};
  for (const auto& [value, control] : controls_) patch.*control = value->load();
  for (const Source& source : kSources)
    for (size_t i = 0; i < kRoutes.size(); ++i)
      patch.*source.depths.*kRoutes[i].depth = depths_[source.index][i]->load();
  return patch;
}

}  // namespace moono
