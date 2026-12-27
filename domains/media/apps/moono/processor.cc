#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <cmath>

#include "domains/media/apps/moono/editor.h"
#include "domains/media/apps/moono/parameters.h"
#include "domains/media/apps/moono/voice.h"

namespace moono {
namespace {

constexpr float kBendRange = 2.0f;  // Semitones, either way.

class Processor final : public juce::AudioProcessor {
 public:
  Processor()
      : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo())) {}

  const juce::String getName() const override { return JucePlugin_Name; }

  bool isBusesLayoutSupported(const BusesLayout& layout) const override {
    const auto out = layout.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
  }

  void prepareToPlay(double sample_rate, int) override {
    voice_.Prepare(static_cast<float>(sample_rate));
  }
  void releaseResources() override {}
  void reset() override { voice_.Silence(); }

  void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override {
    const juce::ScopedNoDenormals no_denormals;
    audio.clear();
    if (audio.getNumChannels() == 0) return;

    const Patch patch = patch_.Read();
    float* const out = audio.getWritePointer(0);
    int sample = 0;
    const auto render_until = [&](int end) {
      for (; sample < end; ++sample) out[sample] = voice_.Next(patch);
    };
    for (const auto event : midi) {
      render_until(juce::jmin(event.samplePosition, audio.getNumSamples()));
      // Everything handled is this short. Copying a longer message allocates.
      if (event.numBytes <= 3) Handle(event.getMessage(), patch);
    }
    render_until(audio.getNumSamples());
    lfo_phase_.store(voice_.lfo_phase(), std::memory_order_relaxed);

    for (int channel = 1; channel < audio.getNumChannels(); ++channel)
      audio.copyFrom(channel, 0, audio, 0, 0, audio.getNumSamples());
  }

  // Plays on unheard, so that a key released during a bypass is released.
  void processBlockBypassed(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override {
    processBlock(audio, midi);
    audio.clear();
  }

  void getStateInformation(juce::MemoryBlock& dest) override {
    if (const auto xml = state_.copyState().createXml()) copyXmlToBinary(*xml, dest);
  }

  void setStateInformation(const void* data, int size) override {
    const auto xml = getXmlFromBinary(data, size);
    if (xml == nullptr || !xml->hasTagName(state_.state.getType())) return;
    // One NaN would stick in the voice for good. Without a value, a parameter
    // loads its default.
    for (auto* parameter : xml->getChildIterator())
      if (!std::isfinite(parameter->getDoubleAttribute("value")))
        parameter->removeAttribute("value");
    state_.replaceState(juce::ValueTree::fromXml(*xml));
  }

  double getTailLengthSeconds() const override { return patch_.Read().release_s; }
  bool acceptsMidi() const override { return true; }
  bool producesMidi() const override { return false; }
  bool hasEditor() const override { return true; }
  juce::AudioProcessorEditor* createEditor() override {
    return CreateEditor(*this, state_, lfo_phase_).release();
  }
  int getNumPrograms() override { return 1; }
  int getCurrentProgram() override { return 0; }
  void setCurrentProgram(int) override {}
  const juce::String getProgramName(int) override { return {}; }
  void changeProgramName(int, const juce::String&) override {}

 private:
  void Handle(const juce::MidiMessage& message, const Patch& patch) {
    if (message.isNoteOn()) {
      voice_.NoteOn(message.getNoteNumber(), message.getFloatVelocity(), patch.glide_always);
    } else if (message.isNoteOff()) {
      voice_.NoteOff(message.getNoteNumber());
    } else if (message.isPitchWheel()) {
      const auto bend = static_cast<float>(message.getPitchWheelValue() - 8192) / 8192.0f;
      voice_.Bend(bend * kBendRange);
    } else if (message.isAllNotesOff()) {
      voice_.ReleaseAll();
    } else if (message.isAllSoundOff()) {
      voice_.Silence();
    }
  }

  juce::AudioProcessorValueTreeState state_{*this, nullptr, "Moono", CreateParameters()};
  const PatchReader patch_{state_};
  Voice voice_;
  std::atomic<float> lfo_phase_{0.0f};  // For the editor to draw.
};

}  // namespace
}  // namespace moono

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new moono::Processor; }
