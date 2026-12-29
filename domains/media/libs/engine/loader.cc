#include "domains/media/libs/engine/loader.h"

namespace engine {

std::unique_ptr<juce::AudioPluginInstance> Load(juce::AudioPluginFormat& format,
                                                const juce::PluginDescription& plugin, double rate,
                                                int block, juce::String& error) {
  auto loaded = format.createInstanceFromDescription(plugin, rate, block, error);
  if (loaded == nullptr) return nullptr;
  loaded->prepareToPlay(rate, block);
  // JUCE's lists of notes grow as they fill, and stay that size. This is as many as they take
  // in a block, all of them releases of notes that aren't held. One sample is enough to send them.
  constexpr int kMostEvents = 2048;
  juce::MidiBuffer midi;
  if (loaded->acceptsMidi())
    for (int i = 0; i < kMostEvents; ++i)
      midi.addEvent(juce::MidiMessage::noteOff(1 + i / 128, i % 128), 0);
  juce::AudioBuffer<float> audio(
      juce::jmax(loaded->getTotalNumInputChannels(), loaded->getTotalNumOutputChannels()), 1);
  audio.clear();
  loaded->processBlock(audio, midi);
  // Started again, so that the settings it is given next are the first it plays.
  loaded->releaseResources();
  loaded->prepareToPlay(rate, block);
  return loaded;
}

}  // namespace engine
