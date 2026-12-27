#ifndef DOMAINS_MEDIA_LIBS_AUDIO_DSP_STEREO_H
#define DOMAINS_MEDIA_LIBS_AUDIO_DSP_STEREO_H

namespace audio {

struct Frame {
  float left = 0.0f;
  float right = 0.0f;
};

// Puts a sound somewhere from -1, all left, to 1, all right, with the same power
// wherever that is. In the middle, each side has the sound as it came.
Frame Pan(float sample, float side);

}  // namespace audio

#endif
