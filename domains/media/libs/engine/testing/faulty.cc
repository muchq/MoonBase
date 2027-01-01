#include <juce_audio_processors/juce_audio_processors.h>
#include <sys/resource.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdlib>
#include <thread>
#include <utility>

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

void UpsetTheScreen() {
  juce::DynamicLibrary x11("libX11.so.6");
  const auto open = reinterpret_cast<void* (*)(const char*)>(x11.getFunction("XOpenDisplay"));
  const auto map = reinterpret_cast<int (*)(void*, unsigned long)>(x11.getFunction("XMapWindow"));
  const auto sync = reinterpret_cast<int (*)(void*, int)>(x11.getFunction("XSync"));
  void* const display = open(nullptr);
  map(display, 1);  // There is no such window.
  sync(display, 0);
}

class Faulty final : public juce::AudioProcessor, private juce::Timer {
 public:
  class Window final : public juce::AudioProcessorEditor, private juce::Timer {
   public:
    explicit Window(Faulty& faulty)
        : AudioProcessorEditor(faulty), faulty_(faulty), restless_(Restless()) {
      setSize(200, 100);
      startTimer(10);
    }

   private:
    void paint(juce::Graphics& g) override {
      g.fillAll(juce::Colours::orange);
      static_cast<juce::AudioProcessorParameter*>(faulty_.level_)->setValue(kSeenLevel);
    }
    bool Restless() const { return std::abs(faulty_.level_->get() - kRestlessLevel) < 1e-3f; }
    void timerCallback() override {
      if (std::exchange(restless_, false) || Restless())
        faulty_.level_->setValueNotifyingHost(kRestedLevel);
      if (faulty_.in_window_ == kAbortsInItsWindow) std::abort();
      if (faulty_.in_window_ == kHangsInItsWindow) Hang();
      if (faulty_.in_window_.exchange(0) == kUpsetsTheScreen) UpsetTheScreen();
    }

    Faulty& faulty_;
    bool restless_;  // As it opened.
  };

  Faulty()
      : AudioProcessor(BusesProperties().withOutput("Out", juce::AudioChannelSet::stereo())),
        level_(new juce::AudioParameterFloat({"level", 1}, "Level", 0.0f, 1.0f, 0.25f)),
        meter_(new juce::AudioParameterFloat(
            {"meter", 1}, "Meter", juce::NormalisableRange<float>(0.0f, 1.0f), 0.0f,
            juce::AudioParameterFloatAttributes().withAutomatable(false))) {
    addParameter(level_);
    addParameter(meter_);
    startTimer(10);
  }
  ~Faulty() override {
    stopTimer();
    if (later_ == kAbortsAsItGoes) std::abort();
    if (later_ == kHangsAsItGoes) Hang();
  }

 private:
  void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override {
    for (const auto event : midi) {
      const auto message = event.getMessage();
      if (message.isNoteOn()) Start(message.getNoteNumber());
      if (message.isNoteOff()) held_ = false;
    }
    if (behind_) std::this_thread::sleep_for(std::chrono::milliseconds(15));
    // Out of tune is as bad as silent.
    const bool sounds =
        held_ && getSampleRate() == 48000 && getBlockSize() >= audio.getNumSamples();
    for (int c = 0; c < audio.getNumChannels(); ++c)
      juce::FloatVectorOperations::fill(audio.getWritePointer(c), sounds ? level_->get() : 0.0f,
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
      case kSoundsOffline:
        held_ = isNonRealtime() && getpriority(PRIO_PROCESS, 0) > 0;
        break;
      case kFallsBehind:
        behind_ = true;
        break;
      case kAbortsInItsWindow:
      case kHangsInItsWindow:
      case kUpsetsTheScreen:
        in_window_ = note;
        break;
      default:
        held_ = note >= kFaults;
        if (!held_) fault_ = note;
    }
  }

  void timerCallback() override {
    const int fault = fault_.exchange(0);
    if (fault == kHangsOnItsTimer) Hang();
    if (fault == kTurnsUp || fault == kTurnsDown) {
      level_->beginChangeGesture();
      level_->setValueNotifyingHost(fault == kTurnsUp ? 0.75f : 0.5f);
      level_->endChangeGesture();
    }
    if (fault == kTurnsItself) level_->setValueNotifyingHost(0.5f);
    if (fault == kHolds) level_->beginChangeGesture();
    if (fault == kDrags) {
      level_->beginChangeGesture();
      drags_ = 100;
    }
    if (drags_ > 0) {
      level_->setValueNotifyingHost(0.5f + 0.002f * static_cast<float>(--drags_));
      if (drags_ == 0) level_->endChangeGesture();
    }
    if (fault == kTurnsQuietly)
      static_cast<juce::AudioProcessorParameter*>(level_)->setValue(0.75f);
    if (fault == kChangesProgram) {
      program_ = 1;
      updateHostDisplay(ChangeDetails().withProgramChanged(true));
      level_->setValueNotifyingHost(0.75f);
      meter_->beginChangeGesture();
      meter_->setValueNotifyingHost(0.5f);
      meter_->endChangeGesture();
    }
    if (fault > kTurnsUp) later_ = fault;
    if (later_ == kMeters) meter_->setValueNotifyingHost(meter_->get() > 0.5f ? 0.25f : 0.75f);
    if ((fault > kTurnsUp && fault != kTurnsQuietly && fault != kChangesProgram &&
         fault != kMeters) ||
        later_ == kFidgets)
      updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
  }

  void getStateInformation(juce::MemoryBlock& settings) override {
    if (later_ == kAbortsWhenAsked) std::abort();
    if (later_ == kExitsWhenAsked) std::_Exit(0);
    if (later_ == kHangsWhenAsked) Hang();
    if (later_ == kSlowWhenAsked) std::this_thread::sleep_for(std::chrono::seconds(3));
    juce::MemoryOutputStream out(settings, false);
    out.writeFloat(level_->get());
    if (rewrites_) out.writeInt(1);
    out.flush();
    if (later_ == kTurnsUpLate)
      static_cast<juce::AudioProcessorParameter*>(level_)->setValue(0.75f);
  }
  void setStateInformation(const void* data, int size) override {
    const float level = juce::MemoryInputStream(data, static_cast<size_t>(size), false).readFloat();
    const auto is = [&](float other) { return std::abs(level - other) < 1e-3f; };
    if (is(kDeadlyLevel)) std::abort();
    if (is(kDeadlyThreadLevel)) {
      std::thread([] { std::abort(); }).detach();
      Hang();
    }
    rewrites_ = is(kRewritesLevel);
    if (is(kSlowLevel)) std::this_thread::sleep_for(std::chrono::seconds(2));
    level_->setValueNotifyingHost(level);
  }

  const juce::String getName() const override { return JucePlugin_Name; }
  void prepareToPlay(double, int) override { held_ = false; }
  void releaseResources() override {}
  bool acceptsMidi() const override { return true; }
  bool producesMidi() const override { return false; }
  double getTailLengthSeconds() const override { return 0.0; }
  int getNumPrograms() override { return 2; }
  int getCurrentProgram() override { return program_; }
  void setCurrentProgram(int program) override { program_ = program; }
  const juce::String getProgramName(int at) override { return at == 0 ? "Soft" : "Loud"; }
  void changeProgramName(int, const juce::String&) override {}
  bool hasEditor() const override { return true; }
  juce::AudioProcessorEditor* createEditor() override { return new Window(*this); }

  juce::AudioParameterFloat *const level_, *const meter_;
  bool held_ = false, behind_ = false, rewrites_ = false;
  std::atomic<int> fault_ = 0, in_window_ = 0;
  int later_ = 0, program_ = 0, drags_ = 0;
};

}  // namespace
}  // namespace engine::testing

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new engine::testing::Faulty(); }
