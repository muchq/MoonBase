#ifndef DOMAINS_MEDIA_LIBS_AUDIO_DSP_REVERB_H
#define DOMAINS_MEDIA_LIBS_AUDIO_DSP_REVERB_H

#include <algorithm>
#include <array>
#include <bit>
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

// A tail for any sound: sixteen echoes that feed each other, after enough of a scatter that
// none stands out.
//
// Nothing in the loop adds to the sound. The sixteen are mixed by a rotation, and what is read
// between two samples is never louder than they are, so each time round is quieter than the last.
// With grains in flight that is so on average: one that takes off can repeat a little of what was
// just heard, and leaves out as much elsewhere.
class Reverb {
 public:
  static constexpr float kSmallest = 3.0f, kLargest = 40.0f;  // Metres.
  static constexpr float kShortest = 0.3f, kLongest = 30.0f;  // Seconds, of decay.
  static constexpr float kLongestPreDelay = 0.25f;            // Seconds.

  // How long after a sound its tail is 80 dB down, wherever the controls were before.
  static double Tail(const ReverbSettings& settings);
  // How long the very highest take to fall by 60 dB, next to the rest.
  static float HighsLast(const ReverbSettings& settings);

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

  // Lines that each hold what went by, and how far back it is heard. A new distance slides there,
  // in pitch, and ends on a whole sample.
  template <size_t kCount>
  class Lines {
   public:
    using Values = std::array<float, kCount>;

    // Only this allocates.
    void Prepare(int longest) {
      past_.assign(std::bit_ceil(static_cast<size_t>(longest) + 8), Values{});
      next_ = 0;
    }
    // At once, however long it is.
    void Clear() { filled_ = 0; }
    void Add(const Values& frame) {
      past_[next_] = frame;
      next_ = (next_ + 1) & (past_.size() - 1);
      filled_ = std::min(filled_ + 1, static_cast<int>(past_.size()));
    }
    // What a line was given that many samples ago, the last being 1.
    float At(size_t line, int ago) const {
      if (ago > filled_) return 0.0f;
      return past_[(next_ - static_cast<size_t>(ago)) & (past_.size() - 1)][line];
    }

    void Aim(size_t line, float samples) { to_[line] = std::round(samples); }
    void Snap() { back_ = to_; }
    void Slide(double easing);
    double back(size_t line) const { return back_[line]; }
    // What it hears, on a straight line between two samples.
    float Read(size_t line) const {
      const int whole = static_cast<int>(back_[line]);
      const float along = static_cast<float>(back_[line] - whole), from = At(line, whole);
      return along == 0.0f ? from : from + along * (At(line, whole + 1) - from);
    }

   private:
    std::vector<Values> past_;  // A power of two long.
    size_t next_ = 0;
    int filled_ = 0;  // Samples since it was cleared.
    // In double, as the last steps of a slide are too small for a float this large.
    std::array<double, kCount> back_{}, to_{};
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
  float Fly(size_t line, float roosting);

  float sample_rate_ = 48000.0f;
  float smoothing_ = 1.0f, damping_ = 1.0f;
  double easing_ = 1.0;
  bool fresh_ = true;

  Lines<2> waiting_;
  std::array<Lines<kLines>, kScatters> scatters_;
  Lines<kLines> loop_;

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
