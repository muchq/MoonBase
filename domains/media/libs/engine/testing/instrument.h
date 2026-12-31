#ifndef DOMAINS_MEDIA_LIBS_ENGINE_TESTING_INSTRUMENT_H
#define DOMAINS_MEDIA_LIBS_ENGINE_TESTING_INSTRUMENT_H

#include <juce_audio_processors/juce_audio_processors.h>

namespace engine::testing {

// The parts of an instrument that a test seldom cares about.
class Instrument : public juce::AudioProcessor {
 public:
  explicit Instrument(int channels = 2)
      : AudioProcessor(BusesProperties().withOutput(
            "Out", juce::AudioChannelSet::canonicalChannelSet(channels))) {}
  // One that works on sound.
  Instrument(int in, int out)
      : AudioProcessor(BusesProperties()
                           .withInput("In", juce::AudioChannelSet::canonicalChannelSet(in))
                           .withOutput("Out", juce::AudioChannelSet::canonicalChannelSet(out))) {}

  explicit Instrument(const BusesProperties& buses) : AudioProcessor(buses) {}

  void prepareToPlay(double, int) override {}
  void releaseResources() override {}
  const juce::String getName() const override { return "Instrument"; }
  bool acceptsMidi() const override { return true; }
  bool producesMidi() const override { return false; }
  double getTailLengthSeconds() const override { return 0.0; }
  int getNumPrograms() override { return 1; }
  int getCurrentProgram() override { return 0; }
  void setCurrentProgram(int) override {}
  const juce::String getProgramName(int) override { return {}; }
  void changeProgramName(int, const juce::String&) override {}
  bool hasEditor() const override { return false; }
  juce::AudioProcessorEditor* createEditor() override { return nullptr; }
  void getStateInformation(juce::MemoryBlock&) override {}
  void setStateInformation(const void*, int) override {}
};

}  // namespace engine::testing

#endif
