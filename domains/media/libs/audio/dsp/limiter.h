#ifndef DOMAINS_MEDIA_LIBS_AUDIO_DSP_LIMITER_H
#define DOMAINS_MEDIA_LIBS_AUDIO_DSP_LIMITER_H

#include <array>
#include <cstddef>
#include <vector>

#include "domains/media/libs/audio/dsp/poles.h"
#include "domains/media/libs/audio/dsp/smoothing.h"

namespace audio {

struct LimiterSettings {
  float threshold_db = 0.0f;  // What comes out at the ceiling.
  float ceiling_db = -1.0f;
  float release_s = 0.1f;  // For all but e^-1 of the reduction to go.
  bool automatic = true;   // Finds its own release.
  bool bypassed = false;
};

// What a stretch of sound came to.
struct LimiterLevels {
  float out = 0.0f;           // Its peak, as a gain.
  float reduction_db = 0.0f;  // The most it was turned down.
};

// Raises everything by as much as the ceiling is above the threshold, and turns
// down whatever would then go over: the samples, and the wave between them. Both
// sides move together, so the stereo picture stays put.
class Limiter {
 public:
  // Allocates. The rest never does.
  void Prepare(float sample_rate);
  // Forgets the sound, and starts at the next settings instead of moving to them.
  void Reset();
  // How many samples late the sound comes out, bypassed or not.
  int latency() const { return latency_; }

  // In place. `right` is null for mono.
  LimiterLevels Process(const LimiterSettings& settings, float* left, float* right, int samples);

 private:
  // How loud the very top of the range has lately been.
  struct Top {
    std::array<Poles, 2> poles;
    float flip = 1.0f;
    float square = 0.0f;
    float Next(float in);
  };
  struct Side {
    std::vector<float> dry;     // As it came in, for the bypass.
    std::vector<float> driven;  // Raised.
    Top top;
  };

  // The highest that either side goes from the last sample with enough after it to
  // tell, up to the next.
  float Peak();
  // The largest demand still ahead of the sample about to come out.
  float Hold(float demand_db);
  // How far down to be, given that.
  double Follow(double held_db, const LimiterSettings& settings);

  float sample_rate_ = 48000.0f;
  int latency_ = 0;
  bool fresh_ = true;

  // Each sound is written twice, `size_` apart, so that any stretch is in one piece.
  Side sides_[2];
  size_t size_ = 0;
  size_t now_ = 0;
  size_t sides_used_ = 2;

  // The demands that may yet be the largest, oldest first, in a ring.
  struct Demand {
    float db;
    unsigned long long at;
  };
  std::vector<Demand> demands_;
  size_t first_ = 0;
  size_t count_ = 0;
  unsigned long long clock_ = 0;

  // In double, as a sample of a long release is too small a step for a float.
  double reduction_db_ = 0.0;
  double lasting_db_ = 0.0;  // What of it is not from passing peaks.
  float waited_ = 0.0f;      // Seconds since a peak last reached that.
  double fall_ = 0.0, passing_fall_ = 0.0, lasting_fall_ = 0.0, noticing_ = 0.0;

  // The mean over a window, twice, so that the gain moves in a smooth S.
  struct Mean {
    std::vector<double> window;
    size_t at = 0;
    double sum = 0.0;
    double Next(double value);
    void Fill(double value);
  };
  Mean means_[2];

  float smoothing_ = 1.0f;
  Smoothed drive_, ceiling_, wet_;
};

}  // namespace audio

#endif
