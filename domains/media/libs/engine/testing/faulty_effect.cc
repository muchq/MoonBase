#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <vector>

#include "domains/media/libs/engine/testing/faults.h"

namespace engine::testing {
namespace {

// Multiplies by its level, as late as its settings say, and aborts if what it hears is too loud.
// Takes away what is in its sidechain first, if it has one.
class FaultyEffect final : public juce::AudioProcessor, private juce::Timer {
 public:
  FaultyEffect()
      : AudioProcessor(BusesProperties()
                           .withInput("In", juce::AudioChannelSet::stereo())
                           .withInput("Sidechain", juce::AudioChannelSet::stereo())
                           .withOutput("Out", juce::AudioChannelSet::stereo())),
        level_(new juce::AudioParameterFloat({"level", 1}, "Level", 0.0f, 1.0f, 0.5f)),
        lateness_(new juce::AudioParameterFloat({"late", 1}, "Late", 0.0f, 1.0f, 0.0f)) {
    addParameter(level_);
    addParameter(lateness_);
    for (auto& side : last_) side.resize(48000);
  }

  ~FaultyEffect() override { stopTimer(); }

 private:
  void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer&) override {
    if (audio.getMagnitude(0, audio.getNumSamples()) > kLoudEnoughToAbort) {
      while (Has(kHangingLevel)) juce::Thread::sleep(100);
      std::abort();
    }
    const bool hears = getChannelCountOfBus(true, 1) == 2;
    const float shows = hears && Has(kShowsSidechainLevel) ? kSidechainShows : 0.0f;
    for (int i = 0; i < audio.getNumSamples(); ++i, ++at_)
      for (int c = 0; c < std::min(2, audio.getNumChannels()); ++c) {
        auto& last = last_[static_cast<size_t>(c)];
        last[at_ % last.size()] =
            audio.getSample(c, i) - (hears ? audio.getSample(c + 2, i) : 0.0f);
        audio.setSample(
            c, i,
            last[(at_ + last.size() - static_cast<size_t>(late_)) % last.size()] * level_->get() +
                shows);
      }
  }

  void getStateInformation(juce::MemoryBlock& settings) override {
    juce::MemoryOutputStream out(settings, false);
    out.writeFloat(level_->get());
    out.writeFloat(lateness_->get());
  }
  void setStateInformation(const void* data, int size) override {
    juce::MemoryInputStream in(data, static_cast<size_t>(size), false);
    level_->setValueNotifyingHost(in.readFloat());
    lateness_->setValueNotifyingHost(in.readFloat());
    if (Has(kSlowLevel)) juce::Thread::sleep(2000);
    if (Has(kLateLaterLevel)) return startTimer(500);
    BeLate();
  }
  void timerCallback() override {
    stopTimer();
    BeLate();
  }
  bool Has(float level) const { return std::abs(level_->get() - level) < 1e-3f; }
  void BeLate() {
    late_ = juce::roundToInt(lateness_->get() * 24000);
    setLatencySamples(late_);
  }

  bool isBusesLayoutSupported(const BusesLayout& layout) const override {
    return AudioProcessor::isBusesLayoutSupported(layout) &&
           !(Has(kNoSidechainLevel) && layout.getNumChannels(true, 1) > 0);
  }
  const juce::String getName() const override { return JucePlugin_Name; }
  void prepareToPlay(double, int) override {
    for (auto& side : last_) std::ranges::fill(side, 0.0f);
  }
  void releaseResources() override {}
  bool acceptsMidi() const override { return false; }
  bool producesMidi() const override { return false; }
  double getTailLengthSeconds() const override { return 0.0; }
  int getNumPrograms() override { return 1; }
  int getCurrentProgram() override { return 0; }
  void setCurrentProgram(int) override {}
  const juce::String getProgramName(int) override { return {}; }
  void changeProgramName(int, const juce::String&) override {}
  bool hasEditor() const override { return true; }
  juce::AudioProcessorEditor* createEditor() override {
    return new juce::GenericAudioProcessorEditor(*this);
  }

  juce::AudioParameterFloat *const level_, *const lateness_;  // Of half a second.
  std::array<std::vector<float>, 2> last_;
  size_t at_ = 0;
  std::atomic<int> late_ = 0;
};

}  // namespace
}  // namespace engine::testing

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
  return new engine::testing::FaultyEffect();
}
