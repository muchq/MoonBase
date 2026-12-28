#ifndef DOMAINS_MEDIA_LIBS_AUDIO_DSP_LIMITER_H
#define DOMAINS_MEDIA_LIBS_AUDIO_DSP_LIMITER_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "domains/media/libs/audio/dsp/smoothing.h"

namespace audio {

struct LimiterSettings {
  float threshold_db = 0.0f;  // Whatever is this loud comes out at the ceiling.
  float ceiling_db = 0.0f;
  bool automatic = true;   // Lets go fast after a hit, and slowly under a held sound.
  float release_s = 0.1f;  // To let go of 90% of the reduction, unless it is automatic.
};

// A stereo limiter that sees peaks coming, so it turns down ahead of them. Both
// sides turn down alike, and the ceiling also holds between samples.
class Limiter {
 public:
  using Frame = std::array<float, 2>;

  // Allocates. Nothing else does.
  void Prepare(float sample_rate);
  void Reset();
  // How many samples later a sound comes out.
  int latency() const { return static_cast<int>(delay_.size()); }

  // For the frames after it.
  void Follow(const LimiterSettings& settings);
  Frame Next(Frame in);
  // What the last frame was turned down by: 1 when it wasn't.
  float gain() const { return gain_; }

 private:
  // Between each two samples, how far from nothing a wave gets, stereo or not.
  class PeakFinder {
   public:
    // Samples it needs from after the place it looks at.
    static constexpr int kReach = 32;

    PeakFinder();
    void Reset() { recent_ = {}; }
    // From `kReach` samples ago until just before the sample after that.
    float Next(std::array<float, 2> in);

   private:
    static constexpr size_t kTaps = 2 * kReach;
    static constexpr size_t kSteps = 8;  // The first is the sample itself.

    std::array<std::array<float, kSteps>, kTaps> kernel_;
    // Twice over, so that the last kTaps are always in one piece.
    std::array<std::array<float, 2 * kTaps>, 2> recent_{};
    size_t next_ = 0;
  };

  // The highest of the last few values.
  class Highest {
   public:
    void Prepare(size_t count);
    void Reset();
    float Next(float value);

   private:
    struct Entry {
      float value;
      std::uint64_t at;
    };
    std::vector<Entry> falling_;  // Those that a later one doesn't beat, in a ring.
    size_t first_ = 0;
    size_t size_ = 0;
    std::uint64_t now_ = 0;
  };

  // The average of the last few gains. It counts in whole numbers, so that it never
  // drifts, and rounds down.
  class Average {
   public:
    static constexpr std::int64_t kOne = std::int64_t{1} << 40;

    void Prepare(size_t count);
    void Reset();
    std::int64_t Next(std::int64_t gain);

   private:
    std::vector<std::int64_t> recent_;
    size_t next_ = 0;
    std::int64_t sum_ = 0;
  };

  // The reduction to use when at least `needed` is, both as logarithms of a gain.
  float Release(float needed);

  float sample_rate_ = 48000.0f;
  // How much of the way each of these goes in a sample.
  float smoothing_ = 1.0f;
  float fast_ = 1.0f;
  float hold_ = 1.0f;
  float slow_ = 1.0f;

  // What the knobs ask for.
  float drive_target_ = 1.0f;
  float ceiling_target_ = 1.0f;
  bool automatic_ = true;
  float release_ = 1.0f;
  bool fresh_ = true;  // Nothing has played, so there is nothing to smooth.

  Smoothed drive_;
  Smoothed ceiling_;
  PeakFinder peaks_;
  Highest highest_;
  float reduction_ = 0.0f;
  // On automatic, what the peaks of a held sound ask for. It lets go no further
  // between them.
  Highest lately_;
  float held_ = 0.0f;
  std::array<Average, 2> averages_;
  float gain_ = 1.0f;
  std::vector<Frame> delay_;
  size_t next_ = 0;
};

}  // namespace audio

#endif
