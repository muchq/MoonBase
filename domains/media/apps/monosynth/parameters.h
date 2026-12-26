#ifndef DOMAINS_MEDIA_APPS_MONOSYNTH_PARAMETERS_H
#define DOMAINS_MEDIA_APPS_MONOSYNTH_PARAMETERS_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>

#include "domains/media/apps/monosynth/voice.h"

namespace monosynth {

// Hosts store these IDs in saved sessions and automation: never change one.
namespace id {
inline constexpr char kWave[] = "wave";
inline constexpr char kGlide[] = "glide";
inline constexpr char kCutoff[] = "cutoff";
inline constexpr char kResonance[] = "resonance";
inline constexpr char kSweep[] = "sweep";
inline constexpr char kAttack[] = "attack";
inline constexpr char kDecay[] = "decay";
inline constexpr char kSustain[] = "sustain";
inline constexpr char kRelease[] = "release";
inline constexpr char kLevel[] = "level";
}  // namespace id

juce::AudioProcessorValueTreeState::ParameterLayout CreateParameters();

// Reads the current settings without locking, from any thread.
class PatchReader {
 public:
  explicit PatchReader(const juce::AudioProcessorValueTreeState& state);
  Patch Read() const;

 private:
  const std::atomic<float>& wave_;
  const std::atomic<float>& glide_;
  const std::atomic<float>& cutoff_;
  const std::atomic<float>& resonance_;
  const std::atomic<float>& sweep_;
  const std::atomic<float>& attack_;
  const std::atomic<float>& decay_;
  const std::atomic<float>& sustain_;
  const std::atomic<float>& release_;
  const std::atomic<float>& level_;
};

}  // namespace monosynth

#endif
