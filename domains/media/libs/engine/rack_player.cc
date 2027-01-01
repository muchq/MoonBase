#include "domains/media/libs/engine/rack_player.h"

#include <algorithm>

namespace engine {

void RackPlayer::audioDeviceAboutToStart(juce::AudioIODevice* device) {
  rack_.Prepare(device->getCurrentSampleRate(), device->getCurrentBufferSizeSamples(),
                device->getOutputLatencyInSamples());
  lately_ = 0;
}

void RackPlayer::audioDeviceIOCallbackWithContext(const float* const*, int, float* const* out,
                                                  int channels, int samples,
                                                  const juce::AudioIODeviceCallbackContext&) {
  const auto now = [] { return juce::Time::getMillisecondCounterHiRes() * 0.001; };
  const double began = now();
  rack_.Play(out, channels, samples, began);
  if (samples == 0) return;
  constexpr double kFollows = 0.2;
  const double took = (now() - began) * rack_.rate() / samples;
  lately_ = std::min(1.0, lately_ + kFollows * (took - lately_));
  Raise(load_, took >= 1.0 ? 1.0f : static_cast<float>(lately_));  // A late one is heard.
}

}  // namespace engine
