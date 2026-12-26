#include "domains/media/apps/monosynth/parameters.h"

#include <memory>

namespace monosynth {
namespace {

constexpr float kLevelFloorDb = -60.0f;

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

constexpr Unit kOctaves = {[](float value, int) { return juce::String(value, 1) + " oct"; },
                           [](const juce::String& text) { return text.getFloatValue(); }};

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

std::unique_ptr<juce::RangedAudioParameter> Float(const char* id, const char* name, Range range,
                                                  float initial, const Unit& unit) {
  juce::NormalisableRange<float> scale(range.low, range.high);
  scale.setSkewForCentre(range.centre);
  return std::make_unique<juce::AudioParameterFloat>(juce::ParameterID(id, 1), name, scale, initial,
                                                     juce::AudioParameterFloatAttributes()
                                                         .withStringFromValueFunction(unit.format)
                                                         .withValueFromStringFunction(unit.parse));
}

}  // namespace

juce::AudioProcessorValueTreeState::ParameterLayout CreateParameters() {
  const Patch initial;
  return {
      // In the order of the Wave enum.
      std::make_unique<juce::AudioParameterChoice>(juce::ParameterID(id::kWave, 1), "Wave",
                                                   juce::StringArray{"Saw", "Square", "Triangle"},
                                                   static_cast<int>(initial.wave)),
      Float(id::kGlide, "Glide", {0.0f, 1.0f, 0.2f}, initial.glide_s, kSeconds),
      Float(id::kCutoff, "Cutoff", {20.0f, 20000.0f, 632.0f}, initial.cutoff_hz, kHertz),
      Float(id::kResonance, "Resonance", {0.0f, 1.0f, 0.5f}, initial.resonance, kPercent),
      Float(id::kSweep, "Sweep", {0.0f, 6.0f, 3.0f}, initial.sweep_octaves, kOctaves),
      Float(id::kAttack, "Attack", {0.001f, 5.0f, 0.2f}, initial.attack_s, kSeconds),
      Float(id::kDecay, "Decay", {0.005f, 5.0f, 0.4f}, initial.decay_s, kSeconds),
      Float(id::kSustain, "Sustain", {0.0f, 1.0f, 0.5f}, initial.sustain, kPercent),
      Float(id::kRelease, "Release", {0.005f, 5.0f, 0.4f}, initial.release_s, kSeconds),
      Float(id::kLevel, "Level", {kLevelFloorDb, 0.0f, -12.0f},
            juce::Decibels::gainToDecibels(initial.level), kDecibels),
  };
}

PatchReader::PatchReader(const juce::AudioProcessorValueTreeState& state)
    : wave_(*state.getRawParameterValue(id::kWave)),
      glide_(*state.getRawParameterValue(id::kGlide)),
      cutoff_(*state.getRawParameterValue(id::kCutoff)),
      resonance_(*state.getRawParameterValue(id::kResonance)),
      sweep_(*state.getRawParameterValue(id::kSweep)),
      attack_(*state.getRawParameterValue(id::kAttack)),
      decay_(*state.getRawParameterValue(id::kDecay)),
      sustain_(*state.getRawParameterValue(id::kSustain)),
      release_(*state.getRawParameterValue(id::kRelease)),
      level_(*state.getRawParameterValue(id::kLevel)) {}

Patch PatchReader::Read() const {
  return {.wave = static_cast<Wave>(juce::roundToInt(wave_.load())),
          .glide_s = glide_,
          .cutoff_hz = cutoff_,
          .resonance = resonance_,
          .sweep_octaves = sweep_,
          .attack_s = attack_,
          .decay_s = decay_,
          .sustain = sustain_,
          .release_s = release_,
          .level = juce::Decibels::decibelsToGain(level_.load(), kLevelFloorDb)};
}

}  // namespace monosynth
