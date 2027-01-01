#include <juce_audio_processors/juce_audio_processors.h>

namespace engine::testing {
namespace {

using Set = juce::AudioChannelSet;

// An effect that leaves what it hears alone, and has two more outputs to move others with. They are
// off until a host turns them on. The first is always at 0.5 and the second at 0.25. Given
// any settings it lets no one do that. Those that it saves are how often it was got ready.
class Modulator final : public juce::AudioProcessor {
 public:
  Modulator()
      : AudioProcessor(BusesProperties()
                           .withInput("In", Set::stereo())
                           .withOutput("Out", Set::stereo())
                           .withOutput("Envelope", Set::mono(), false)
                           .withOutput("Wave", Set::mono(), false)) {}

 private:
  bool isBusesLayoutSupported(const BusesLayout&) const override { return !refuses_; }
  void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer&) override {
    for (int bus = 1; bus < getBusCount(false); ++bus)
      for (int c = 0; c < getChannelCountOfBus(false, bus); ++c)
        juce::FloatVectorOperations::fill(
            audio.getWritePointer(getChannelIndexInProcessBlockBuffer(false, bus, c)),
            bus == 1 ? 0.5f : 0.25f, audio.getNumSamples());
  }

  const juce::String getName() const override { return JucePlugin_Name; }
  void prepareToPlay(double, int) override { ++prepared_; }
  void releaseResources() override {}
  bool acceptsMidi() const override { return false; }
  bool producesMidi() const override { return false; }
  double getTailLengthSeconds() const override { return 0.0; }
  int getNumPrograms() override { return 1; }
  int getCurrentProgram() override { return 0; }
  void setCurrentProgram(int) override {}
  const juce::String getProgramName(int) override { return {}; }
  void changeProgramName(int, const juce::String&) override {}
  bool hasEditor() const override { return false; }
  juce::AudioProcessorEditor* createEditor() override { return nullptr; }
  void getStateInformation(juce::MemoryBlock& saved) override {
    saved.replaceAll(&prepared_, sizeof(prepared_));
  }
  void setStateInformation(const void*, int) override { refuses_ = true; }

  bool refuses_ = false;
  int prepared_ = 0;
};

}  // namespace
}  // namespace engine::testing

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
  return new engine::testing::Modulator();
}
