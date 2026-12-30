#ifndef DOMAINS_MEDIA_LIBS_AUDIO_PLUGIN_PARAMETERS_H
#define DOMAINS_MEDIA_LIBS_AUDIO_PLUGIN_PARAMETERS_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

// Makes parameters that read well in an editor and a host.
//
// An Audio Unit numbers its parameters in the order of their versions, so one
// added to a plug-in after a release needs a later `version` than the rest.
namespace audio {

// How a value reads in the editor and the host, and how typed text reads back.
struct Unit {
  juce::String (*format)(float value, int max_length);
  float (*parse)(const juce::String& text);
};

inline constexpr float kSilentDb = -60.0f;  // Where a level reads "Off".
inline constexpr float kNoLowCut = 20.0f;   // Where a low cut does, up to half a hertz over.

extern const Unit kSeconds;
extern const Unit kQuickSeconds;  // For where tenths of a millisecond count.
extern const Unit kHertz;
extern const Unit kLowCut;
extern const Unit kSlowHertz;  // For what is counted in seconds.
extern const Unit kPercent;
extern const Unit kDecibels;
extern const Unit kCents;
extern const Unit kWidth;  // Of a band, in octaves.
extern const Unit kMetres;
// These always have a sign.
extern const Unit kSemitones;
extern const Unit kOctaves;
extern const Unit kGain;
extern const Unit kShare;

struct Range {
  float low;
  float high;
  float centre;  // The value at twelve o'clock.
};

// Equal steps for equal ratios, so that an octave is as wide anywhere.
juce::NormalisableRange<float> Ratios(float low, float high);

std::unique_ptr<juce::RangedAudioParameter> FloatOn(const juce::String& id,
                                                    const juce::String& name,
                                                    const juce::NormalisableRange<float>& scale,
                                                    float initial, const Unit& unit,
                                                    int version = 1);
std::unique_ptr<juce::RangedAudioParameter> Float(const juce::String& id, const juce::String& name,
                                                  Range range, float initial, const Unit& unit,
                                                  int version = 1);
std::unique_ptr<juce::RangedAudioParameter> Choice(const juce::String& id, const juce::String& name,
                                                   const juce::StringArray& choices, int initial,
                                                   int version = 1);

// How many copies an oscillator has.
std::unique_ptr<juce::RangedAudioParameter> UnisonOf(const juce::String& id, int initial,
                                                     int version);

// Which of kNoteLengths an LFO keeps to.
std::unique_ptr<juce::RangedAudioParameter> Sync(const juce::String& id, const juce::String& name,
                                                 int initial, int version);

}  // namespace audio

#endif
