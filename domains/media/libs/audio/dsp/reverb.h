#ifndef DOMAINS_MEDIA_LIBS_AUDIO_DSP_REVERB_H
#define DOMAINS_MEDIA_LIBS_AUDIO_DSP_REVERB_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <random>
#include <vector>

#include "domains/media/libs/audio/dsp/poles.h"
#include "domains/media/libs/audio/dsp/smoothing.h"

namespace audio {

struct ReverbSettings {
  float size_m = 12.0f;      // How far sound goes from one wall to the next, on average.
  float decay_s = 2.5f;      // Until the tail is 60 dB down.
  float pre_delay_s = 0.0f;  // Until it starts.
  float damping = 0.4f;      // How much sooner the highs go: at 1, in a tenth of the time.
  float flutter = 0.25f;     // How far the walls sway.
  float flight = 0.0f;       // How much of the tail takes off, an octave at a time.
  float low_cut_hz = 0.0f;   // What is under this is left out of the tail. If 0, nothing is.
  float width = 1.0f;        // 0 for the same on both sides.
  float mix = 0.3f;          // The rest is what came in.
  bool bypassed = false;
};

// Samples that went by, for each of a number of lines.
template <size_t kLines>
class History {
 public:
  using Frame = std::array<float, kLines>;

  // Only this allocates.
  void Prepare(int longest);
  // At once, however long it is.
  void Clear() { filled_ = 0; }
  void Add(const Frame& frame) {
    past_[next_] = frame;
    next_ = (next_ + 1) & (past_.size() - 1);
    filled_ = std::min(filled_ + 1, static_cast<int>(past_.size()));
  }
  // What a line was given that many frames ago, the last being 1.
  float At(size_t line, int ago) const {
    if (ago > filled_) return 0.0f;
    return past_[(next_ - static_cast<size_t>(ago)) & (past_.size() - 1)][line];
  }

 private:
  std::vector<Frame> past_;  // A power of two long.
  size_t next_ = 0;
  int filled_ = 0;  // Frames since it was cleared.
};

// How far back each of a number of lines is heard, in samples. A new distance slides there, in
// pitch, and ends on a whole sample.
template <size_t kLines>
struct Distances {
  void Aim(size_t line, float samples) { to[line] = std::round(samples); }
  void Snap() { now = to; }
  void Slide(float easing);

  std::array<float, kLines> now{}, to{};
};

// A tail for any sound: sixteen echoes that feed each other, after enough of a scatter that
// none stands out.
//
// Nothing in the loop can add to the sound. The sixteen are mixed by a rotation, what is read
// between two samples is never louder than they are, and a grain that takes off replaces one that
// would have stayed. So whatever the settings, each time round is quieter than the last.
class Reverb {
 public:
  static constexpr float kSmallest = 3.0f, kLargest = 40.0f;  // Metres.
  static constexpr float kShortest = 0.3f, kLongest = 30.0f;  // Seconds, of decay.
  static constexpr float kLongestPreDelay = 0.25f;            // Seconds.

  // How long after a sound its tail is 80 dB down, wherever the controls were before.
  static double Tail(const ReverbSettings& settings);

  // Only this allocates.
  void Prepare(float sample_rate);
  // Forgets the sound, and starts at the next settings instead of moving to them.
  void Reset();
  // In place. `right` is null for mono.
  void Process(const ReverbSettings& settings, float* left, float* right, int samples);

 private:
  static constexpr size_t kLines = 16;
  static constexpr size_t kScatters = 3;
  static constexpr size_t kFlying = 4;  // The first lines, whose grains can take off.
  using Frame = std::array<float, kLines>;

  struct Scatter {
    History<kLines> past;
    Distances<kLines> back;
  };
  // A stretch of a line, as it is or read at twice the speed.
  struct Grain {
    bool flies = false;
    int ago = 0;  // Where it is read, if it flies.
  };
  struct Wing {
    Grain last, now;
    int age = 0;  // Samples since `now` began.
  };

  void Aim(const ReverbSettings& settings);
  // What the decay asks of each line, for the time it takes.
  void SetGains(const ReverbSettings& settings);
  void Diffuse(Frame& frame);
  Frame Heard(const ReverbSettings& settings);
  float Roosting(size_t line, float sway) const;
  float Flying(size_t line, Grain& grain) const;
  float Fly(size_t line, float roosting, float flight);

  float sample_rate_ = 48000.0f;
  float smoothing_ = 1.0f, easing_ = 1.0f, damping_ = 1.0f;
  bool fresh_ = true;

  History<2> waiting_;
  Distances<2> pre_delay_;
  std::array<Scatter, kScatters> scatters_;
  History<kLines> loop_;
  Distances<kLines> walls_;

  int until_gains_ = 0;
  Frame low_gain_{}, high_gain_{}, low_to_{}, high_to_{};
  std::array<float, kFlying> climb_{}, chance_{};  // The gain of a grain's detour, and its odds.
  Frame lows_{}, phase_{}, pace_{};
  std::array<Wing, kFlying> wings_;
  std::minstd_rand random_;

  std::array<Poles, 2> low_cut_;
  float level_to_ = 1.0f;
  Smoothed level_, sway_, low_pitch_, cuts_low_, width_, mix_;
};

}  // namespace audio

#endif
