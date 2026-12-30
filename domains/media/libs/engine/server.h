#ifndef DOMAINS_MEDIA_LIBS_ENGINE_SERVER_H
#define DOMAINS_MEDIA_LIBS_ENGINE_SERVER_H

#include <juce_audio_devices/juce_audio_devices.h>

#include <functional>
#include <memory>

#include "domains/media/libs/engine/midi_ports.h"

namespace engine {

// What the program that Engine starts does, for as long as the app is there: plays its plug-ins
// through an output, and from the keyboards. Each of these makes what a test has in place of the
// system's. Returns only if no app started it.
int Serve(const std::function<std::unique_ptr<juce::AudioIODeviceType>()>& outputs = nullptr,
          const std::function<std::unique_ptr<MidiPorts>()>& ports = nullptr);

}  // namespace engine

#endif
