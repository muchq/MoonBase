#ifndef DOMAINS_MEDIA_LIBS_AUDIO_PLUGIN_PLUGIN_H
#define DOMAINS_MEDIA_LIBS_AUDIO_PLUGIN_PLUGIN_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <vector>

#include "domains/media/libs/audio/dsp/song.h"
#include "domains/media/libs/audio/presets/presets.h"
#include "domains/media/libs/audio/presets/randomize.h"

namespace audio {

// What the host sees of any plug-in, whatever it does with sound: a name,
// parameters, and a sound that the project keeps.
class Plugin : public juce::AudioProcessor {
 public:
  // `name` is also what projects and presets are filed under: see Presets.
  Plugin(const BusesProperties& buses, const juce::String& name,
         juce::AudioProcessorValueTreeState::ParameterLayout parameters,
         const std::vector<FactorySound>& factory, Chances chances = {});

  const juce::String getName() const final { return name_; }
  void releaseResources() final {}

  void getStateInformation(juce::MemoryBlock& dest) final;
  void setStateInformation(const void* data, int size) final;

  bool producesMidi() const override { return false; }
  bool hasEditor() const final { return true; }
  // Hosts have programs for what Presets does.
  int getNumPrograms() final { return 1; }
  int getCurrentProgram() final { return 0; }
  void setCurrentProgram(int) final {}
  const juce::String getProgramName(int) final { return {}; }
  void changeProgramName(int, const juce::String&) final {}

  Presets& presets() { return presets_; }

 protected:
  const juce::AudioProcessorValueTreeState& state() const { return state_; }
  juce::AudioProcessorValueTreeState& state() { return state_; }

  // As the block being played starts. For the audio thread alone, as is the next.
  const Song& song() const { return song_; }
  // Before anything else in a block.
  void AskForTheSong();

 private:
  const juce::String name_;
  juce::AudioProcessorValueTreeState state_;
  Presets presets_;
  Song song_;
};

}  // namespace audio

#endif
