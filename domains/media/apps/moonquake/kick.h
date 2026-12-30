#ifndef DOMAINS_MEDIA_APPS_MOONQUAKE_KICK_H
#define DOMAINS_MEDIA_APPS_MOONQUAKE_KICK_H

#include <cstdint>

#include "domains/media/libs/audio/dsp/filter.h"
#include "domains/media/libs/audio/dsp/smoothing.h"

// A kick drum: a sine or something brighter that falls to its pitch, with a click on the front. No
// JUCE.
namespace moonquake {

// The overtones to mix into the sine. Each starts where it does, at zero.
enum class Overtones : std::uint8_t { kTriangle, kSquare, kSaw };
enum class DriveType : std::uint8_t { kSoft, kHard, kFold };
enum class ClickType : std::uint8_t { kTick, kNoise };

// What a kick is made of, in the units of its knobs.
struct Patch {
  // The pitch starts `drop_semitones` above `tune_hz` and lands on it.
  float tune_hz = 49.0f;
  float drop_semitones = 45.0f;
  float drop_s = 0.12f;
  float drop_curve = 0.6f;      // 0 falls evenly. 1 does nearly all of it at once.
  float tail_semitones = 0.0f;  // How much further it slides, by the end.
  bool key_track = false;       // Or every key plays the same kick.

  Overtones overtones = Overtones::kTriangle;
  float harmonics = 0.0f;

  float attack_s = 0.0f;
  // After the attack it falls from `start` to `dip`, then rises to full for the hold.
  float dip_s = 0.0f;  // To the bottom. At 0 there is no dip, and it starts in full.
  float start = 0.7f;
  float dip = 0.15f;
  float rise_s = 0.1f;
  float hold_s = 0.04f;  // At full.
  float decay_s = 0.36f;
  float decay_curve = 0.25f;

  ClickType click_type = ClickType::kNoise;
  float click = 0.35f;
  float click_hz = 3000.0f;
  float click_s = 0.012f;

  DriveType drive_type = DriveType::kSoft;
  float drive_db = 6.0f;
  float velocity = 0.5f;  // How much softer a soft hit is.
  float level_db = -3.0f;

  bool operator==(const Patch&) const = default;
};

inline constexpr int kRoot = 36;               // The key that plays at `tune_hz`, tracked or not.
inline constexpr float kShortestDip = 0.002f;  // Any less is a click, so it is no dip.
inline constexpr float kSilentDb = -60.0f;

struct Hit {
  int note = kRoot;
  float velocity = 1.0f;

  bool operator==(const Hit&) const = default;
};

float Gain(float db);
// A sample through the drive.
float Driven(const Patch& patch, float in);

// These say what a hit does, for the sound and the picture alike.
float Hertz(const Patch& patch, const Hit& hit, float seconds);
// As far as the body swings each way, before the level.
float Loudness(const Patch& patch, const Hit& hit, float seconds);
// How long the dip is, there and back. Nothing without one.
float DipLength(const Patch& patch);
// When the body starts to fall, is over, and then the click too.
float DecayStart(const Patch& patch);
float BodyLength(const Patch& patch);
float Length(const Patch& patch);

// Plays one hit at a time. Each plays out in full, as the patch was when it was struck.
class Kick {
 public:
  void Prepare(float sample_rate);
  void Silence();
  // The hit before, if any, fades under the new one.
  void Strike(const Patch& patch, const Hit& hit);
  void Bend(float semitones);
  // The next sample, always within +/- 1. The level is the one setting to move during a hit.
  float Next(float level_db);

  bool idle() const { return !sounding_ && tail_ == 0.0f; }
  float seconds() const { return static_cast<float>(age_) / sample_rate_; }  // Since the strike.
  float left() const { return sounding_ ? Length(patch_) - seconds() : 0.0f; }

 private:
  float Click(float seconds);

  float sample_rate_ = 48000.0f;
  Patch patch_;
  Hit hit_;
  bool sounding_ = false;
  int age_ = 0;  // In samples.
  double phase_ = 0.0;
  float even_ = 1.0f;  // Brings the wave's peak to 1.
  float bend_ = 1.0f;  // As a ratio.
  std::uint32_t noise_ = 0;
  audio::Filter filter_;
  float last_ = 0.0f;
  float tail_ = 0.0f;  // What is left of the hit before.
  audio::Smoothed level_;
  // How fast the tail fades and the level moves.
  float fade_ = 0.0f;
  float glide_ = 0.0f;
};

}  // namespace moonquake

#endif
