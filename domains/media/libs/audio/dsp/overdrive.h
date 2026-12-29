#ifndef DOMAINS_MEDIA_LIBS_AUDIO_DSP_OVERDRIVE_H
#define DOMAINS_MEDIA_LIBS_AUDIO_DSP_OVERDRIVE_H

#include <array>
#include <cstddef>

#include "domains/media/libs/audio/dsp/poles.h"
#include "domains/media/libs/audio/dsp/smoothing.h"

namespace audio {

enum class OverdriveShape {
  kTape,  // Bends the peaks over, alike on both sides.
  kTube,  // The same, but leaning to one side, further the louder it is.
  kClip,  // Leaves everything alone up to a level, and cuts it off there.
  kFold,  // Turns the peaks back on themselves.
};
inline constexpr size_t kOverdriveShapes = 4;

struct OverdriveSettings {
  OverdriveShape shape = OverdriveShape::kTape;
  float drive_db = 12.0f;  // 0 to kMostDriveDb.
  float tone_hz = 0.0f;    // The driven sound ends here, or if 0, has everything.
  float output_db = 0.0f;
  float mix = 1.0f;  // The rest is what came in.
  bool bypassed = false;
};
inline constexpr float kMostDriveDb = 36.0f;

// What a shape does to a steady tone with this peak, before it goes in.
class OverdriveCurve {
 public:
  OverdriveCurve(OverdriveShape shape, float drive_db, float peak);
  // Where a height of the wave ends up.
  float At(float in) const;
  // The same, as loud as it is played and with its offset taken away.
  float Played(float in) const { return makeup_ * (At(in) - offset_); }

 private:
  OverdriveShape shape_;
  float gain_, bias_, makeup_;
  float offset_ = 0.0f;
};

// Pushes a sound into one of four shapes. More drive changes the sound but not how loud a
// tone at -12 dB comes out, up to 3 kHz. Over that, folding can move most of it out of range.
// From 44.1 kHz up it works at 352.8 kHz or more, where the harmonics have room, so next to
// nothing folds back. The dry sound is as late as the driven one.
class Overdrive {
 public:
  // Nothing here allocates.
  void Prepare(float sample_rate);
  // Forgets the sound, and starts at the next settings instead of moving to them.
  void Reset();
  // How many samples late the sound comes out, bypassed or not.
  static constexpr int latency() { return static_cast<int>(kReach) - 1; }
  // How long it can be heard after the sound stops.
  static constexpr double tail_seconds() { return 0.5; }

  // In place. `right` is null for mono. Returns the peak of what came in, as a gain.
  float Process(const OverdriveSettings& settings, float* left, float* right, int samples);

 private:
  static constexpr size_t kReach = 48;  // Samples that each filter weighs up.
  static constexpr size_t kMost = 8;    // Times the sample rate.
  using Frame = std::array<float, kMost>;
  using Weights = std::array<Frame, kReach>;
  using Shares = std::array<float, kOverdriveShapes>;

  struct Side {
    // In rings. All but the first are written twice, so that any stretch is in one piece.
    std::array<float, kReach> dry{};
    std::array<float, 2 * kReach> driven{};
    std::array<Frame, 2 * kReach> shaped{};
    float last = 0.0f;    // The end of the last frame, before it was shaped.
    float height = 0.0f;  // How high the driven wave lately is, on average.
    float offset = 0.0f;
    Poles tone;
  };
  // The driven sound, from what has just been put in `driven`. `fold` is how much of that
  // the folder gets.
  float Next(Side& side, const Shares& shares, float fold) const;

  float sample_rate_ = 48000.0f;
  size_t times_ = kMost;
  Weights up_{}, down_{};
  float smoothing_ = 1.0f, leaning_ = 1.0f, settling_ = 1.0f;
  bool fresh_ = true;

  std::array<Side, 2> sides_;
  size_t now_ = 0;
  std::array<Smoothed, kOverdriveShapes> shares_;  // How much of each shape is heard.
  Smoothed drive_db_, tone_hz_, toned_, output_, mix_, on_;
};

}  // namespace audio

#endif
