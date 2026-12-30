#include "domains/media/libs/engine/rack_player.h"

namespace engine {

void RackPlayer::audioDeviceAboutToStart(juce::AudioIODevice* device) {
  rack_.Prepare(device->getCurrentSampleRate(), device->getCurrentBufferSizeSamples(),
                device->getOutputLatencyInSamples());
}

void RackPlayer::audioDeviceIOCallbackWithContext(const float* const*, int, float* const* out,
                                                  int channels, int samples,
                                                  const juce::AudioIODeviceCallbackContext&) {
  rack_.Play(out, channels, samples, juce::Time::getMillisecondCounterHiRes() * 0.001);
}

}  // namespace engine
