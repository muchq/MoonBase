#ifndef DOMAINS_MEDIA_LIBS_ENGINE_RACK_PLAYER_H
#define DOMAINS_MEDIA_LIBS_ENGINE_RACK_PLAYER_H

#include <juce_audio_devices/juce_audio_devices.h>

#include "domains/media/libs/engine/rack.h"

namespace engine {

// Plays a rack through whatever output it is given to.
class RackPlayer final : public juce::AudioIODeviceCallback {
 public:
  explicit RackPlayer(Rack& rack) : rack_(rack) {}

 private:
  void audioDeviceAboutToStart(juce::AudioIODevice* device) override;
  void audioDeviceStopped() override {}
  void audioDeviceIOCallbackWithContext(const float* const*, int, float* const* out, int channels,
                                        int samples,
                                        const juce::AudioIODeviceCallbackContext&) override;

  Rack& rack_;
};

}  // namespace engine

#endif
