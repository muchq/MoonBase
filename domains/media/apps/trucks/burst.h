#ifndef DOMAINS_MEDIA_APPS_TRUCKS_BURST_H
#define DOMAINS_MEDIA_APPS_TRUCKS_BURST_H

namespace trucks {

// An envelope that plays out once struck, and can strike again by itself: evenly, as
// hands clap a little apart, or closer and softer each time, as a dropped board comes
// to rest.
struct Contour {
  float attack_s = 0.0f;
  float hold_s = 0.0f;
  float decay_s = 0.25f;
  float curve = 0.6f;   // -1 stays up and then drops, 0 falls evenly, 1 drops at once.
  float hits = 1.0f;    // A whole number.
  float gap_s = 0.01f;  // From the first hit to the second.
  // How much of its speed each bounce keeps, 0..1. A ball that keeps half comes back half
  // as hard, after half as long.
  float bounce = 1.0f;

  bool operator==(const Contour&) const = default;
};

inline constexpr int kMostHits = 17;

// From 1 to 0 as `along` goes from 0 to 1, and 0 from there on.
float Fall(float along, float curve);

// When a hit starts, counting from 0. Each but the last is over as the next begins.
float StartOf(const Contour& contour, int hit);
float Length(const Contour& contour);
// 0..1, for drawing.
float LevelAt(const Contour& contour, float seconds);

// How long each part of a hit is, in seconds.
struct Stages {
  float rise = 0.0f, hold = 0.0f, fall = 0.0f;
};

class Burst {
 public:
  void Reset() { *this = {}; }
  // Rises from wherever it is, so that a second strike doesn't click. Keeps the contour
  // it was struck with.
  void Strike(const Contour& contour);
  // `stretch` is how many times longer to fall for than the contour says.
  float Next(float sample_rate, float stretch = 1.0f);

  bool idle() const { return !sounding_; }
  // How much longer it sounds, in seconds.
  float Remaining(float stretch) const;
  // Since the hit now playing, and how hard that was, 0..1.
  float seconds() const { return static_cast<float>(seconds_); }
  float strength() const { return strength_; }

 private:
  Contour contour_;
  bool sounding_ = false;
  int hit_ = 0, last_ = 0;
  Stages stages_;  // Of that hit, with this stretch.
  float stretch_ = 0.0f;
  double seconds_ = 0.0;
  float strength_ = 0.0f;
  float from_ = 0.0f;  // Where the strike found it.
  float level_ = 0.0f;
};

}  // namespace trucks

#endif
