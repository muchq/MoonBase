#ifndef DOMAINS_MEDIA_LIBS_AUDIO_DSP_DELAY_H
#define DOMAINS_MEDIA_LIBS_AUDIO_DSP_DELAY_H

#include <array>
#include <cstddef>
#include <vector>

#include "domains/media/libs/audio/dsp/poles.h"
#include "domains/media/libs/audio/dsp/smoothing.h"
#include "domains/media/libs/audio/dsp/song.h"

namespace audio {

struct DelaySettings {
  float time_s = 0.3f;       // From one repeat to the next.
  float feedback = 0.4f;     // How loud each repeat is, next to the one before.
  float low_cut_hz = 0.0f;   // What is under this is left out of every repeat, and more so each
  float high_cut_hz = 0.0f;  // time. So is what is over this. If 0, neither does anything.
  bool ping_pong = false;    // Left, then right, and so on. Mono has no sides to swap.
  float mix = 0.35f;         // The rest is what came in.
  bool bypassed = false;
};

// Repeats a sound, on the sample. A change of time slides there as a tape would, in pitch.
class Delay {
 public:
  static constexpr float kShortest = 0.001f, kLongest = 4.0f;  // Seconds.

  // How long a note lasts, halved until it is no longer than the longest.
  static float SecondsOf(const NoteLength& note, const Song& song);
  // How long after a sound its repeats are 80 dB down. Over an hour counts as infinite.
  static double Tail(const DelaySettings& settings);
  // The same when the settings have only just changed, and its repeats came from `behind_s` ago.
  static double TailAfterAChange(const DelaySettings& settings, float behind_s);

  // Only this allocates.
  void Prepare(float sample_rate);
  // Forgets the sound, and starts at the next settings instead of moving to them.
  void Reset();
  // In place. `right` is null for mono.
  void Process(const DelaySettings& settings, float* left, float* right, int samples);
  // How long ago what repeats now came in, in seconds. On the way to a new time, it is between.
  float behind_s() const { return static_cast<float>(delay_ / sample_rate_); }

 private:
  using Sides = std::array<float, 2>;

  // What went in that many samples before the next.
  float Before(size_t side, int samples) const;
  float Tap(size_t side) const;
  void Slide(double to);

  float sample_rate_ = 48000.0f;
  float smoothing_ = 1.0f;
  double easing_ = 1.0;
  bool fresh_ = true;

  std::array<std::vector<float>, 2> line_;  // A power of two long.
  size_t next_ = 0;
  // Samples since the last reset, and since the last that could be heard. Both stop at the
  // length of the line.
  int filled_ = 0, quiet_ = 0;
  double delay_ = 0.0;  // In samples, and whole except on the way to another.

  std::array<Poles, 2> low_cut_, high_cut_;
  Smoothed low_pitch_, high_pitch_, cuts_low_, cuts_high_;
  Smoothed feedback_, crossed_, mix_;
};

}  // namespace audio

#endif
