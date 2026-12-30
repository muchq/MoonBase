#include "domains/media/libs/audio/plugin/parameters.h"

#include <algorithm>
#include <cmath>

#include "domains/media/libs/audio/dsp/copies.h"
#include "domains/media/libs/audio/dsp/song.h"

namespace audio {
namespace {

// A signed amount to two places, never "-0.00".
juce::String Signed(float value) {
  const float rounded = std::round(value * 100.0f) / 100.0f;
  return rounded == 0.0f ? "0.00" : (rounded > 0.0f ? "+" : "") + juce::String(rounded, 2);
}

float Number(const juce::String& text) { return text.getFloatValue(); }

}  // namespace

constinit const Unit kSeconds = {
    [](float s, int) {
      const int ms = juce::roundToInt(s * 1000.0f);
      return ms < 1000 ? juce::String(ms) + " ms" : juce::String(s, 2) + " s";
    },
    [](const juce::String& text) {
      const bool seconds = text.containsIgnoreCase("s") && !text.containsIgnoreCase("ms");
      return text.getFloatValue() / (seconds ? 1.0f : 1000.0f);
    }};

constinit const Unit kQuickSeconds = {
    [](float s, int length) {
      return s < 0.00995f ? juce::String(s * 1000.0f, 1) + " ms" : kSeconds.format(s, length);
    },
    [](const juce::String& text) { return kSeconds.parse(text); }};

constinit const Unit kHertz = {
    [](float hz, int) {
      const int whole = juce::roundToInt(hz);
      return whole < 1000 ? juce::String(whole) + " Hz" : juce::String(hz / 1000.0f, 2) + " kHz";
    },
    [](const juce::String& text) {
      return text.getFloatValue() * (text.containsIgnoreCase("k") ? 1000.0f : 1.0f);
    }};

constinit const Unit kLowCut = {
    [](float hz, int length) {
      return hz < kNoLowCut + 0.5f ? juce::String("Off") : kHertz.format(hz, length);
    },
    [](const juce::String& text) {
      return text.containsIgnoreCase("off") ? kNoLowCut : kHertz.parse(text);
    }};

constinit const Unit kPercent = {
    [](float value, int) { return juce::String(juce::roundToInt(value * 100.0f)) + "%"; },
    [](const juce::String& text) { return text.getFloatValue() / 100.0f; }};

constinit const Unit kSemitones = {[](float value, int) { return Signed(value) + " st"; }, Number};
constinit const Unit kCents = {[](float value, int) { return juce::String(value, 1) + " ct"; },
                               Number};
constinit const Unit kOctaves = {[](float value, int) { return Signed(value) + " oct"; }, Number};
constinit const Unit kWidth = {[](float value, int) { return juce::String(value, 2) + " oct"; },
                               Number};
constinit const Unit kMetres = {
    [](float metres, int) {
      return (metres < 9.95f ? juce::String(metres, 1) : juce::String(juce::roundToInt(metres))) +
             " m";
    },
    Number};
constinit const Unit kGain = {[](float value, int) { return Signed(value) + " dB"; }, Number};
constinit const Unit kShare = {
    [](float value, int) {
      const int percent = juce::roundToInt(value * 100.0f);
      return (percent > 0 ? "+" : "") + juce::String(percent) + "%";
    },
    [](const juce::String& text) { return text.getFloatValue() / 100.0f; }};
constinit const Unit kSlowHertz = {[](float hz, int) { return juce::String(hz, 2) + " Hz"; },
                                   Number};

constinit const Unit kDecibels = {
    [](float db, int) {
      return db <= kSilentDb ? juce::String("Off") : juce::String(db, 1) + " dB";
    },
    [](const juce::String& text) {
      return text.containsIgnoreCase("off") ? kSilentDb : text.getFloatValue();
    }};

std::unique_ptr<juce::RangedAudioParameter> FloatOn(const juce::String& id,
                                                    const juce::String& name,
                                                    const juce::NormalisableRange<float>& scale,
                                                    float initial, const Unit& unit, int version) {
  return std::make_unique<juce::AudioParameterFloat>(juce::ParameterID(id, version), name, scale,
                                                     initial,
                                                     juce::AudioParameterFloatAttributes()
                                                         .withStringFromValueFunction(unit.format)
                                                         .withValueFromStringFunction(unit.parse));
}

std::unique_ptr<juce::RangedAudioParameter> Float(const juce::String& id, const juce::String& name,
                                                  Range range, float initial, const Unit& unit,
                                                  int version) {
  juce::NormalisableRange<float> scale(range.low, range.high);
  scale.setSkewForCentre(range.centre);
  return FloatOn(id, name, scale, initial, unit, version);
}

std::unique_ptr<juce::RangedAudioParameter> Choice(const juce::String& id, const juce::String& name,
                                                   const juce::StringArray& choices, int initial,
                                                   int version) {
  return std::make_unique<juce::AudioParameterChoice>(juce::ParameterID(id, version), name, choices,
                                                      initial);
}

std::unique_ptr<juce::RangedAudioParameter> UnisonOf(const juce::String& id, int initial,
                                                     int version) {
  juce::StringArray names{"Off"};
  for (int copies = 2; copies <= kMostCopies; ++copies) names.add(juce::String(copies));
  return Choice(id, "Unison", names, initial - 1, version);
}

std::unique_ptr<juce::RangedAudioParameter> Sync(const juce::String& id, const juce::String& name,
                                                 int initial, int version) {
  juce::StringArray names;
  for (const auto& length : kNoteLengths) names.add(length.name);
  return Choice(id, name, names, initial, version);
}

juce::NormalisableRange<float> Ratios(float low, float high) {
  return {low, high,
          [](float from, float to, float along) { return from * std::pow(to / from, along); },
          [](float from, float to, float value) {
            return std::log(std::max(value, from) / from) / std::log(to / from);
          }};
}

}  // namespace audio
