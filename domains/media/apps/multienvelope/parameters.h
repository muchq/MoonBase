#ifndef DOMAINS_MEDIA_APPS_MULTIENVELOPE_PARAMETERS_H
#define DOMAINS_MEDIA_APPS_MULTIENVELOPE_PARAMETERS_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <vector>

#include "domains/media/apps/multienvelope/bank.h"
#include "domains/media/libs/audio/presets/presets.h"

namespace multienvelope {

// Never change one: projects and presets are saved by them.
namespace id {

// One of something for each parameter of an envelope or an LFO: its ID, or where its value is.
template <typename T>
struct EnvelopeOf {
  T shape, attack, decay, sustain, release, attack_bend, decay_bend, release_bend, length, notes,
      amount, way, cc;
};
template <typename T>
struct LfoOf {
  T shape, sync, rate, run, polarity, amount, cc;
};
using Envelope = EnvelopeOf<const char*>;
using Lfo = LfoOf<const char*>;

#define MULTIENVELOPE_ENVELOPE(n)                                                            \
  Envelope {                                                                                 \
    "env" #n "_shape", "env" #n "_attack", "env" #n "_decay", "env" #n "_sustain",           \
        "env" #n "_release", "env" #n "_attack_bend", "env" #n "_decay_bend",                \
        "env" #n "_release_bend", "env" #n "_length", "env" #n "_notes", "env" #n "_amount", \
        "env" #n "_way", "env" #n "_cc"                                                      \
  }
#define MULTIENVELOPE_LFO(n)                                                                      \
  Lfo {                                                                                           \
    "lfo" #n "_shape", "lfo" #n "_sync", "lfo" #n "_rate", "lfo" #n "_run", "lfo" #n "_polarity", \
        "lfo" #n "_amount", "lfo" #n "_cc"                                                        \
  }
inline constexpr std::array<Envelope, kEnvelopes> kEnvelope{
    MULTIENVELOPE_ENVELOPE(1), MULTIENVELOPE_ENVELOPE(2), MULTIENVELOPE_ENVELOPE(3),
    MULTIENVELOPE_ENVELOPE(4)};
inline constexpr std::array<Lfo, kLfos> kLfo{MULTIENVELOPE_LFO(1), MULTIENVELOPE_LFO(2),
                                             MULTIENVELOPE_LFO(3), MULTIENVELOPE_LFO(4)};
#undef MULTIENVELOPE_ENVELOPE
#undef MULTIENVELOPE_LFO

}  // namespace id

// What a host and the editor call each output, the envelopes first.
juce::String NameOf(size_t output);

// The highest controller an output can send. Those above it are orders to a synth, such as to
// let go of every note.
inline constexpr int kMostCc = 119;

juce::AudioProcessorValueTreeState::ParameterLayout CreateParameters();
const std::vector<audio::FactorySound>& FactorySounds();

// Reads them. Looking one up is slow, so it does that once.
class PatchReader {
 public:
  explicit PatchReader(const juce::AudioProcessorValueTreeState& state);

  // Both are safe on any thread: they take no lock and allocate nothing.
  Patch Read() const;
  // The MIDI controller each output sends as, or 0 for none.
  std::array<int, kOutputs> Controllers() const;

 private:
  using Value = const std::atomic<float>*;
  std::array<id::EnvelopeOf<Value>, kEnvelopes> envelopes_;
  std::array<id::LfoOf<Value>, kLfos> lfos_;
};

}  // namespace multienvelope

#endif
