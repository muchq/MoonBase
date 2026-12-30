#ifndef DOMAINS_MEDIA_LIBS_AUDIO_PLUGIN_FX_H
#define DOMAINS_MEDIA_LIBS_AUDIO_PLUGIN_FX_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <vector>

#include "domains/media/libs/audio/dsp/effects.h"
#include "domains/media/libs/audio/dsp/song.h"

// The delay and reverb at the end of a synth, with the same controls in each.
namespace audio {

// Hosts store these IDs in saved sessions and automation: never change one.
namespace fx {
inline constexpr char kDelay[] = "delay";
inline constexpr char kDelaySync[] = "delay_sync";
inline constexpr char kDelayTime[] = "delay_time";
inline constexpr char kDelayFeedback[] = "delay_feedback";
inline constexpr char kDelayPingPong[] = "delay_ping_pong";
inline constexpr char kDelayMix[] = "delay_mix";
inline constexpr char kReverb[] = "reverb";
inline constexpr char kReverbSize[] = "reverb_size";
inline constexpr char kReverbDecay[] = "reverb_decay";
inline constexpr char kReverbDamping[] = "reverb_damping";
inline constexpr char kReverbMix[] = "reverb_mix";
inline constexpr std::array kAll{kDelay,         kDelaySync,     kDelayTime, kDelayFeedback,
                                 kDelayPingPong, kDelayMix,      kReverb,    kReverbSize,
                                 kReverbDecay,   kReverbDamping, kReverbMix};
}  // namespace fx

// Both start off. `version` is the synth's for all of them: see parameters.h.
void AddFx(juce::AudioProcessorValueTreeState::ParameterLayout& layout, int version);

// A synth's Chances::kept with these too: chance could wash any sound out.
std::vector<const char*> WithFx(std::vector<const char*> kept);

// What a synth plays each block through.
class Fx {
 public:
  explicit Fx(const juce::AudioProcessorValueTreeState& state);

  // Only this allocates.
  void Prepare(float sample_rate);
  // At once, with whatever still rings.
  void Silence() { effects_.Reset(); }
  // Reads the parameters.
  void StartBlock(const Song& song) { settings_ = Read(song); }
  // In place. `right` is null for mono.
  void Process(float* left, float* right, int samples);

  // How long it rings after the last note has gone. For any thread.
  double Tail() const;

 private:
  using Value = const std::atomic<float>&;

  EffectsSettings Read(const Song& song) const;

  Value delay_, sync_, time_, feedback_, ping_pong_, delay_mix_;
  Value reverb_, size_, decay_, damping_, reverb_mix_;
  EffectsSettings settings_;  // For the block being played.
  Effects effects_;
  std::atomic<float> behind_s_{0.0f};  // As of the last block, for any thread.
};

}  // namespace audio

#endif
