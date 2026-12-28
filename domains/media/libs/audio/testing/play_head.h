#ifndef DOMAINS_MEDIA_LIBS_AUDIO_TESTING_PLAY_HEAD_H
#define DOMAINS_MEDIA_LIBS_AUDIO_TESTING_PLAY_HEAD_H

#include <juce_audio_processors/juce_audio_processors.h>

namespace audio::testing {

// A host's song, wherever a test puts it.
struct PlayHead final : juce::AudioPlayHead {
  juce::Optional<PositionInfo> getPosition() const override { return now; }

  void Play(double bpm, double quarters) {
    now = PositionInfo();
    now->setBpm(bpm);
    now->setPpqPosition(quarters);
    now->setIsPlaying(true);
  }

  juce::Optional<PositionInfo> now;
};

}  // namespace audio::testing

#endif
