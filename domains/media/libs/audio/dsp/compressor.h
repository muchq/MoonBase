#ifndef DOMAINS_MEDIA_LIBS_AUDIO_DSP_COMPRESSOR_H
#define DOMAINS_MEDIA_LIBS_AUDIO_DSP_COMPRESSOR_H

#include <array>

#include "domains/media/libs/audio/dsp/amplitude.h"
#include "domains/media/libs/audio/dsp/poles.h"
#include "domains/media/libs/audio/dsp/smoothing.h"

namespace audio {

struct CompressorSettings {
  float threshold_db = -18.0f;
  float ratio = 3.0f;       // How many dB in for one more out.
  float knee_db = 6.0f;     // How far round the threshold the ratio sets in.
  float attack_s = 0.01f;   // For all but e^-1 of a change to happen.
  float release_s = 0.1f;   // The same, on the way back.
  float low_cut_hz = 0.0f;  // What it listens to starts here, or if 0, has everything.
  float makeup_db = 0.0f;
  float mix = 1.0f;       // The rest is what came in.
  bool external = false;  // Listens to the sidechain, if there is one.
  bool bypassed = false;
};

// What a stretch of sound came to.
struct CompressorLevels {
  float heard = 0.0f;         // The loudest of what it listened to, as a gain.
  float out = 0.0f;           // The peak of what came out, as a gain.
  float reduction_db = 0.0f;  // The most it was turned down, before the mix.
};

// Turns down whatever is over the threshold, by the same on both sides, so the stereo
// picture stays put. Nothing comes out late.
class Compressor {
 public:
  // Nothing here allocates.
  void Prepare(float sample_rate);
  // Forgets the sound, and starts at the next settings instead of moving to them.
  void Reset();

  // In place. `right` is null for mono. So is `side_right`, and `side_left` too with no
  // sidechain, when it listens to the sound itself.
  CompressorLevels Process(const CompressorSettings& settings, float* left, float* right,
                           const float* side_left, const float* side_right, int samples);

  // How far down a steady sound at this level ends up.
  static float ReductionAt(float level_db, const CompressorSettings& settings);

 private:
  float sample_rate_ = 48000.0f;
  float smoothing_ = 1.0f;
  bool fresh_ = true;

  std::array<Poles, 2> low_cut_;
  Amplitude amplitude_;
  // In double, as a sample of a long release is too small a step for a float.
  double reduction_db_ = 0.0;

  Smoothed threshold_, slope_, knee_, cut_hz_, cut_, external_, makeup_, mix_;
};

}  // namespace audio

#endif
