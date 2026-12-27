#ifndef DOMAINS_MEDIA_APPS_MOONO_VOICE_H
#define DOMAINS_MEDIA_APPS_MOONO_VOICE_H

#include <array>
#include <cstdint>
#include <random>

// The synth engine: an oscillator and its sub, a low-pass filter and an envelope. No
// JUCE, no allocation and no locks, so any of it can run on the audio thread.
namespace moono {

enum class Wave : std::uint8_t { kSaw, kPulse, kTriangle, kSine };

// What the LFO does each cycle. Random is a sample and hold: a new level each time.
enum class LfoShape : std::uint8_t { kTriangle, kSquare, kSawUp, kSawDown, kRandom };

// How far one source moves each control it can reach, at full swing. Zero is
// not routed, and a negative depth moves the other way.
struct Depths {
  float tune_semitones = 0.0f;
  float pulse_width = 0.0f;
  float cutoff_octaves = 0.0f;
  float resonance = 0.0f;
  float level_db = 0.0f;
  float sub_level = 0.0f;

  bool operator==(const Depths&) const = default;
};

// Everything a player can set, in the units the engine uses.
struct Patch {
  Wave wave = Wave::kSaw;
  float tune_semitones = 0.0f;
  float pulse_width = 0.7f;      // The high part of the cycle, 0.5..0.95.
  Wave sub_wave = Wave::kPulse;  // Always even.
  int sub_octave = 1;            // How many below the main oscillator.
  float sub_level = 0.0f;        // 0..1, as loud as the main oscillator.
  float glide_s = 0.0f;
  bool glide_always = false;  // Between separate notes too.
  float cutoff_hz = 1200.0f;
  float resonance = 0.25f;  // 0..1
  float attack_s = 0.005f;
  float decay_s = 0.3f;
  float sustain = 0.6f;  // 0..1
  float release_s = 0.2f;
  float level = 0.5f;  // Linear gain, 0..1.
  float lfo_hz = 0.6f;
  LfoShape lfo_shape = LfoShape::kTriangle;
  // The LFO swings each way from where a control is set. The envelope moves it
  // one way, and always shapes the loudness as well.
  Depths lfo{.pulse_width = 0.2f};
  Depths envelope{.cutoff_octaves = 2.0f};

  bool operator==(const Patch&) const = default;
};

// One cycle of `wave` at phase [0, 1), without band-limiting. `width` is the
// high part of a pulse.
float WaveShape(Wave wave, double phase, float width);

// Makes a wave without the aliasing its jumps would add. It runs one sample
// behind, since smoothing a jump also changes the sample before it.
class Oscillator {
 public:
  void Reset();
  // Moves on by `increment` of a cycle, up to half, with the pulse now `width`.
  float Next(Wave wave, float increment, float width);

 private:
  // Smooths a jump of `height`, `ago` of a sample before now.
  void Step(float height, float ago);

  double phase_ = 0.0;  // A float drifts on low notes.
  float width_ = 0.5f;
  float held_ = 0.0f;  // The sample before this one, to be returned next.
  float correction_ = 0.0f;
};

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

// Swings between -1 and 1.
class Lfo {
 public:
  // The next sample. `smoothing` is how much of a jump to cover in each, so that
  // no shape clicks.
  float Next(const Patch& patch, float sample_rate, float smoothing);

  // Where it is in its cycle, 0..1.
  float phase() const { return static_cast<float>(phase_); }

 private:
  float Draw();

  double phase_ = 0.0;                      // A float loses time at slow rates.
  std::minstd_rand random_{1'000'000'007};  // A small seed starts with small numbers.
  float held_ = Draw();                     // What the random shape is at.
  float shape_ = 0.0f;                      // Where the shape was, jumps and all.
  float behind_ = 0.0f;                     // Left to cover since it jumped.
};

// Follows a target over a few milliseconds, so a moved control never clicks.
class Smoothed {
 public:
  void Snap(float value) { value_ = value; }
  float Next(float target, float coefficient) { return value_ += coefficient * (target - value_); }

 private:
  float value_ = 0.0f;
};

// Every depth of one source, each smoothed.
class SmoothedDepths {
 public:
  void Snap(const Depths& depths) { value_ = depths; }
  const Depths& Next(const Depths& target, float coefficient);

 private:
  Depths value_;
};

// Plays the most recent held note. Releasing it returns to the one before.
// Overlapping notes are legato: the pitch glides and the envelope carries on.
class Voice {
 public:
  void Prepare(float sample_rate);
  // With `glide`, slides from the last note even if its key is up.
  void NoteOn(int note, float velocity, bool glide = false);
  void NoteOff(int note);
  void ReleaseAll();
  void Silence();
  void Bend(float semitones) { bend_semitones_ = semitones; }

  // The next sample, always within +/- 1.
  float Next(const Patch& patch);
  bool idle() const { return envelope_.idle(); }

  // Where the LFO is in its cycle, 0..1. It runs whether or not a note plays.
  float lfo_phase() const { return lfo_.phase(); }

 private:
  void GlideTo(int note);

  float sample_rate_ = 44100.0f;
  float smoothing_ = 1.0f;

  std::array<std::uint8_t, 128> held_{};  // Oldest first, no duplicates.
  int held_count_ = 0;
  float pitch_ = 69.0f;   // MIDI note number.
  bool pitched_ = false;  // Whether a note has played, to glide from.
  float glide_ = 0.0f;    // Semitones still to go. Shrinks to nothing.
  float bend_semitones_ = 0.0f;
  float velocity_ = 0.0f;

  Oscillator oscillator_;
  Oscillator sub_;
  Lfo lfo_;
  bool snap_controls_ = true;
  Smoothed tune_;
  Smoothed cutoff_log2_;
  Smoothed resonance_;
  Smoothed pulse_width_;
  Smoothed sub_level_;
  Smoothed gain_;
  SmoothedDepths lfo_depths_;
  SmoothedDepths envelope_depths_;
  LowPass filter_;
  Envelope envelope_;
};

}  // namespace moono

#endif
