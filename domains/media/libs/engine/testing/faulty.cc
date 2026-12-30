#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <thread>

#include "domains/media/libs/engine/testing/faults.h"

namespace engine::testing {
namespace {

[[noreturn]] void Hang() {
  for (;;) std::this_thread::sleep_for(std::chrono::seconds(1));
}

int Overflow(volatile int* above) {
  if (above[0] < 0) return 0;
  volatile int here[1024];
  here[0] = above[0] + 1;
  return Overflow(here) + here[0];
}

class Faulty final : public juce::AudioProcessor, private juce::Timer {
 public:
  Faulty()
      : AudioProcessor(BusesProperties().withOutput("Out", juce::AudioChannelSet::stereo())),
        level_(new juce::AudioParameterFloat({"level", 1}, "Level", 0.0f, 1.0f, 0.25f)) {
    addParameter(level_);
    startTimer(10);
  }
  ~Faulty() override { stopTimer(); }

 private:
  void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override {
    for (const auto event : midi) {
      const auto message = event.getMessage();
      if (message.isNoteOn()) Start(message.getNoteNumber());
      if (message.isNoteOff()) held_ = false;
    }
    for (int c = 0; c < audio.getNumChannels(); ++c)
      juce::FloatVectorOperations::fill(audio.getWritePointer(c), held_ ? level_->get() : 0.0f,
                                        audio.getNumSamples());
  }

  void Start(int note) {
    int top = 0;
    switch (note) {
      case kAborts:
        std::abort();
      case kHangs:
        Hang();
      case kExits:
        std::_Exit(0);
      case kOverflowsTheStack:
        std::_Exit(Overflow(&top));
      case kAbortsOnAThreadOfItsOwn:
        std::thread([] { std::abort(); }).detach();
        break;
      case kIsKilled:
        std::raise(SIGKILL);
        break;
      default:
        held_ = note >= kFaults;
        if (!held_) fault_ = note;
    }
  }

  void timerCallback() override {
    if (const int fault = fault_.exchange(0); fault == kTurnsUp) {
      level_->setValueNotifyingHost(0.75f);
    } else if (fault != 0) {
      when_asked_ = fault;
      updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
    }
  }

  void getStateInformation(juce::MemoryBlock& settings) override {
    if (when_asked_ == kAbortsWhenAsked) std::abort();
    if (when_asked_ == kHangsWhenAsked) Hang();
    juce::MemoryOutputStream(settings, false).writeFloat(level_->get());
  }
  void setStateInformation(const void* data, int size) override {
    const float level = juce::MemoryInputStream(data, static_cast<size_t>(size), false).readFloat();
    if (level == kDeadlyLevel) std::abort();
    level_->setValueNotifyingHost(level);
  }

  const juce::String getName() const override { return JucePlugin_Name; }
  void prepareToPlay(double, int) override {}
  void releaseResources() override {}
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

  juce::AudioParameterFloat* const level_;
  bool held_ = false;
  std::atomic<int> fault_ = 0;
  int when_asked_ = 0;
};

}  // namespace
}  // namespace engine::testing

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new engine::testing::Faulty(); }
