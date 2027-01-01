#ifndef DOMAINS_MEDIA_LIBS_ENGINE_RACK_PLAYER_H
#define DOMAINS_MEDIA_LIBS_ENGINE_RACK_PLAYER_H

#include <juce_audio_devices/juce_audio_devices.h>

#include <atomic>

#include "domains/media/libs/engine/rack.h"

namespace engine {

// Plays a rack through whatever output it is given to.
class RackPlayer final : public juce::AudioIODeviceCallback {
 public:
  // `load` is raised to how much of its time a block took, where 1 is all of it.
  RackPlayer(Rack& rack, std::atomic<float>& load) : rack_(rack), load_(load) {}

 private:
  void audioDeviceAboutToStart(juce::AudioIODevice* device) override;
  void audioDeviceStopped() override {}
  void audioDeviceIOCallbackWithContext(const float* const*, int, float* const* out, int channels,
                                        int samples,
                                        const juce::AudioIODeviceCallbackContext&) override;

  Rack& rack_;
  std::atomic<float>& load_;
  double lately_ = 0;  // That of the last few blocks, as it goes up and down with each.
};

}  // namespace engine

#endif
