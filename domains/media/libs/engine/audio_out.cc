#include "domains/media/libs/engine/audio_out.h"

#include <utility>

namespace engine {

void AudioOut::Pulse::audioDeviceAboutToStart(juce::AudioIODevice* device) {
  sound_.audioDeviceAboutToStart(device);
  ++beats;
}

void AudioOut::Pulse::audioDeviceIOCallbackWithContext(
    const float* const* in, int ins, float* const* out, int outs, int samples,
    const juce::AudioIODeviceCallbackContext& context) {
  ++beats;
  sound_.audioDeviceIOCallbackWithContext(in, ins, out, outs, samples, context);
}

AudioOut::AudioOut(juce::AudioIODeviceCallback& sound, const juce::String& output, int buffer,
                   std::unique_ptr<juce::AudioIODeviceType> outputs)
    : output_(output), buffer_(buffer), pulse_(sound) {
  devices_.addAudioCallback(&pulse_);
  if (outputs != nullptr) devices_.addAudioDeviceType(std::move(outputs));
  devices_.getAvailableDeviceTypes();  // Looks for them.
  Open();
  devices_.addChangeListener(this);
}

AudioOut::~AudioOut() {
  devices_.removeChangeListener(this);
  devices_.removeAudioCallback(&pulse_);
}

juce::StringArray AudioOut::Outputs() const {
  const auto* const type = devices_.getCurrentDeviceTypeObject();
  return type == nullptr ? juce::StringArray() : type->getDeviceNames(false);
}

juce::String AudioOut::Playing() const {
  const auto* const device = devices_.getCurrentAudioDevice();
  return device == nullptr ? juce::String() : device->getName();
}

juce::String AudioOut::Wanted() const {
  const auto names = Outputs();
  if (names.contains(output_)) return output_;
  const auto* const type = devices_.getCurrentDeviceTypeObject();
  return type == nullptr ? juce::String() : names[type->getDefaultDeviceIndex(false)];
}

void AudioOut::Open() {
  const auto open = [&](const juce::String& name) {
    juce::AudioDeviceManager::AudioDeviceSetup setup;
    setup.outputDeviceName = name;
    setup.bufferSize = buffer_;
    devices_.setAudioDeviceSetup(setup, false);
    return Playing().isNotEmpty();
  };
  outputs_ = Outputs();
  wanted_ = Wanted();
  if (open(wanted_)) return;
  for (const auto& name : outputs_)
    if (open(name)) return;
}

void AudioOut::Choose(const juce::String& output, int buffer) {
  output_ = output;
  buffer_ = buffer;
  Open();
  on_change();
}

double AudioOut::SampleRate() const {
  auto* const device = devices_.getCurrentAudioDevice();
  return device == nullptr ? 0.0 : device->getCurrentSampleRate();
}

int AudioOut::BufferSize() const {
  auto* const device = devices_.getCurrentAudioDevice();
  return device == nullptr ? 0 : device->getCurrentBufferSizeSamples();
}

std::vector<int> AudioOut::BufferSizes() const {
  auto* const device = devices_.getCurrentAudioDevice();
  if (device == nullptr) return {};
  std::vector<int> sizes;
  for (const int size : device->getAvailableBufferSizes())
    if ((size >= 64 && size <= 2048 && juce::isPowerOfTwo(size)) || size == BufferSize())
      sizes.push_back(size);
  return sizes;
}

void AudioOut::Follow() {
  // Only when something has changed, as one that won't open would be tried for ever.
  const bool changed = Outputs() != outputs_ || Wanted() != wanted_;
  if (changed && (Playing().isEmpty() || Playing() != Wanted())) Open();
  outputs_ = Outputs();
  wanted_ = Wanted();
}

// JUCE calls this for what this class does too, when there is nothing left to do.
void AudioOut::changeListenerCallback(juce::ChangeBroadcaster*) {
  Follow();
  on_change();
}

void AudioOut::Tick() {
  // Nothing says that one has stopped on Linux, or that a Mac has another for its own.
  if (Playing().isNotEmpty() && pulse_.beats == beats_) {
    devices_.closeAudioDevice();  // Or it would count as open already.
    Open();
    on_change();
  } else {
    Follow();
  }
  beats_ = pulse_.beats;
}

}  // namespace engine
