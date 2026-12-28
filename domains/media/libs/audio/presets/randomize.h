#ifndef DOMAINS_MEDIA_LIBS_AUDIO_PRESETS_RANDOMIZE_H
#define DOMAINS_MEDIA_LIBS_AUDIO_PRESETS_RANDOMIZE_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <cstdint>
#include <functional>
#include <map>
#include <vector>

namespace audio {

// Values by parameter, in the parameter's own units, or a choice's place in its list.
using Sound = std::map<juce::String, float>;

// What chance may do to a plug-in's sound. Every parameter goes in one of the four
// lists.
struct Chances {
  // Lands anywhere from `low` to `high`, evenly along the knob's travel. More `lean`
  // than one keeps it nearer `low`.
  struct Span {
    const char* id;
    float low, high;
    float lean = 1.0f;
  };
  // Lands on one of these, each as likely as its weight.
  struct Pick {
    struct Option {
      float value;
      float weight;
    };
    const char* id;
    std::vector<Option> options;
  };
  // A route's depth. One to three are used at a time, and the rest are at zero.
  struct Way {
    const char* id;
    float most;  // Zero for one that is never used.
  };

  // Options in the order of a choice's list.
  static std::vector<Pick::Option> InOrder(const std::vector<float>& weights);

  std::vector<Span> spans = {};
  std::vector<Pick> picks = {};
  std::vector<Way> ways = {};
  std::vector<const char*> kept = {};  // Left alone.
  // Puts right what only makes sense together, such as a filter over the only
  // oscillator. Called with a whole new sound.
  std::function<void(Sound&)> mend = [](Sound&) {};

  bool empty() const { return spans.empty() && picks.empty() && ways.empty(); }
};

// Where every parameter goes, 0..1 and in the processor's order. An `amount` of one makes a new
// sound. Less goes only that much of the way, and up to a half leaves the picks and routes, which
// can't go part of the way.
std::vector<float> Roll(const juce::AudioProcessorValueTreeState& state, const Chances& chances,
                        float amount, std::uint32_t seed);

}  // namespace audio

#endif
