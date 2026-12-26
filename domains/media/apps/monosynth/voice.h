#ifndef DOMAINS_MEDIA_APPS_MONOSYNTH_VOICE_H
#define DOMAINS_MEDIA_APPS_MONOSYNTH_VOICE_H

#include <array>
#include <cstdint>

// The synth engine: one oscillator, a low-pass filter and an envelope. No
// JUCE, no allocation and no locks, so any of it can run on the audio thread.
namespace monosynth {

enum class Wave : std::uint8_t { kSaw, kSquare, kTriangle };

// Everything a player can set, in the units the engine uses.
struct Patch {
  Wave wave = Wave::kSaw;
  float glide_s = 0.0f;
  float cutoff_hz = 1200.0f;
  float resonance = 0.25f;     // 0..1
  float sweep_octaves = 2.0f;  // How far the envelope opens the filter.
  float attack_s = 0.005f;
  float decay_s = 0.3f;
  float sustain = 0.6f;  // 0..1
  float release_s = 0.2f;
  float level = 0.5f;  // Linear gain, 0..1.

  bool operator==(const Patch&) const = default;
};

// One cycle of `wave` at phase [0, 1), without band-limiting.
float WaveShape(Wave wave, float phase);

// Two-pole state-variable low-pass.
class LowPass {
 public:
  void Reset();
  float Process(float in, float cutoff_hz, float resonance, float sample_rate);

  // The gain Process applies to a sine at `hz`, for drawing the curve.
  static float Magnitude(float hz, float cutoff_hz, float resonance);

 private:
  float band_ = 0.0f;
  float low_ = 0.0f;
};

// Attack, decay to sustain, release. Every stage is an exponential approach.
class Envelope {
 public:
  void Reset();
  void Gate(bool on);
  float Next(const Patch& patch, float sample_rate);
  bool idle() const { return stage_ == Stage::kIdle; }

 private:
  enum class Stage : std::uint8_t { kIdle, kAttack, kDecay, kRelease };
  Stage stage_ = Stage::kIdle;
  float level_ = 0.0f;
};

// Follows a target over a few milliseconds, so a moved control never clicks.
class Smoothed {
 public:
  void Snap(float value) { value_ = value; }
  float Next(float target, float coefficient) { return value_ += coefficient * (target - value_); }

 private:
  float value_ = 0.0f;
};

// Plays the most recent held note. Releasing it returns to the one before.
// Overlapping notes are legato: the pitch glides and the envelope carries on.
class Voice {
 public:
  void Prepare(float sample_rate);
  void NoteOn(int note, float velocity);
  void NoteOff(int note);
  void ReleaseAll();
  void Silence();
  void Bend(float semitones) { bend_semitones_ = semitones; }

  // The next sample, always within +/- patch.level once the level settles.
  float Next(const Patch& patch);
  bool idle() const { return envelope_.idle(); }

 private:
  void GlideTo(int note);

  float sample_rate_ = 44100.0f;
  float smoothing_ = 1.0f;

  std::array<std::uint8_t, 128> held_{};  // Oldest first, no duplicates.
  int held_count_ = 0;
  float pitch_ = 69.0f;  // MIDI note number.
  float glide_ = 0.0f;   // Semitones still to go. Shrinks to nothing.
  float bend_semitones_ = 0.0f;
  float velocity_ = 0.0f;

  float phase_ = 0.0f;
  bool snap_controls_ = true;
  Smoothed cutoff_log2_;
  Smoothed resonance_;
  Smoothed sweep_octaves_;
  Smoothed gain_;
  LowPass filter_;
  Envelope envelope_;
};

}  // namespace monosynth

#endif
