#include "domains/media/libs/audio/plugin/instrument.h"

#include <cmath>
#include <utility>

namespace audio {
namespace {

constexpr float kBendRange = 2.0f;  // Semitones, either way.

}  // namespace

Instrument::Instrument(const juce::String& name,
                       juce::AudioProcessorValueTreeState::ParameterLayout parameters,
                       const std::vector<FactorySound>& factory)
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo())),
      name_(name),
      state_(*this, nullptr, name, std::move(parameters)),
      presets_(state_, factory, Presets::DefaultFolder(name)) {}

bool Instrument::isBusesLayoutSupported(const BusesLayout& layout) const {
  const auto out = layout.getMainOutputChannelSet();
  return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void Instrument::processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) {
  const juce::ScopedNoDenormals no_denormals;
  audio.clear();
  if (audio.getNumChannels() == 0) return;

  AskTheHost();
  StartBlock();
  float* const left = audio.getWritePointer(0);
  float* const right = audio.getNumChannels() > 1 ? audio.getWritePointer(1) : nullptr;
  int sample = 0;
  const auto render_until = [&](int end) {
    if (end <= sample) return;
    if (right == nullptr) {
      Render(left + sample, end - sample);
    } else {
      RenderStereo(left + sample, right + sample, end - sample);
    }
    sample = end;
  };
  for (const auto event : midi) {
    render_until(juce::jmin(event.samplePosition, audio.getNumSamples()));
    // Everything handled is this short. Copying a longer message allocates.
    if (event.numBytes <= 3) Handle(event.getMessage());
  }
  render_until(audio.getNumSamples());
}

// What it doesn't say, or can't mean, stays as it was.
void Instrument::AskTheHost() {
  song_.position.reset();
  const auto* const host = getPlayHead();
  const auto now = host == nullptr ? juce::nullopt : host->getPosition();
  if (!now) return;
  if (const auto bpm = now->getBpm(); bpm && *bpm >= 1.0 && *bpm <= 1000.0) song_.bpm = *bpm;
  if (const auto time = now->getTimeSignature();
      time && time->numerator > 0 && time->denominator > 0)
    song_.bar = 4.0 * time->numerator / time->denominator;
  constexpr double kLongest = 1e9;
  if (const auto at = now->getPpqPosition(); at && now->getIsPlaying() && std::abs(*at) < kLongest)
    song_.position = *at;
}

// Plays on unheard, so that a key released during a bypass is released.
void Instrument::processBlockBypassed(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) {
  processBlock(audio, midi);
  audio.clear();
}

void Instrument::getStateInformation(juce::MemoryBlock& dest) {
  copyXmlToBinary(*presets_.Session(), dest);
}

void Instrument::setStateInformation(const void* data, int size) {
  if (const auto xml = getXmlFromBinary(data, size)) presets_.Restore(*xml);
}

void Instrument::Handle(const juce::MidiMessage& message) {
  if (message.isNoteOn()) {
    NoteOn(message.getNoteNumber(), message.getFloatVelocity());
  } else if (message.isNoteOff()) {
    NoteOff(message.getNoteNumber());
  } else if (message.isPitchWheel()) {
    Bend(static_cast<float>(message.getPitchWheelValue() - 8192) / 8192.0f * kBendRange);
  } else if (message.isAllNotesOff()) {
    ReleaseAll();
  } else if (message.isAllSoundOff()) {
    Silence();
  }
}

}  // namespace audio
