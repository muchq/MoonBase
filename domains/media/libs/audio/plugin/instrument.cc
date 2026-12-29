#include "domains/media/libs/audio/plugin/instrument.h"

#include <cmath>
#include <utility>

namespace audio {
namespace {

constexpr float kBendRange = 2.0f;  // Semitones, either way.

}  // namespace

Instrument::Instrument(const juce::String& name,
                       juce::AudioProcessorValueTreeState::ParameterLayout parameters,
                       const std::vector<FactorySound>& factory, Chances chances)
    : Plugin(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo()), name,
             std::move(parameters), factory, std::move(chances)) {}

bool Instrument::isBusesLayoutSupported(const BusesLayout& layout) const {
  const auto out = layout.getMainOutputChannelSet();
  return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void Instrument::prepareToPlay(double sample_rate, int) {
  pedal_ = false;
  sustained_.reset();
  Prepare(static_cast<float>(sample_rate));
}

void Instrument::reset() {
  pedal_ = false;
  sustained_.reset();
  Silence();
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

void Instrument::Handle(const juce::MidiMessage& message) {
  const auto note = static_cast<size_t>(message.getNoteNumber());
  if (message.isNoteOn()) {
    if (sustained_[note]) NoteOff(message.getNoteNumber());
    sustained_[note] = false;
    NoteOn(message.getNoteNumber(), message.getFloatVelocity());
  } else if (message.isNoteOff()) {
    if (pedal_) {
      sustained_[note] = true;
    } else {
      NoteOff(message.getNoteNumber());
    }
  } else if (message.isPitchWheel()) {
    Bend(static_cast<float>(message.getPitchWheelValue() - 8192) / 8192.0f * kBendRange);
  } else if (message.isControllerOfType(1)) {
    Wheel(static_cast<float>(message.getControllerValue()) / 127.0f);
  } else if (message.isControllerOfType(64)) {
    Pedal(message.getControllerValue() >= 64);
  } else if (message.isResetAllControllers()) {
    Bend(0.0f);
    Wheel(0.0f);
    Pedal(false);
  } else if (message.isAllNotesOff()) {
    sustained_.reset();
    ReleaseAll();
  } else if (message.isAllSoundOff()) {
    sustained_.reset();
    Silence();
  }
}

void Instrument::Pedal(bool down) {
  pedal_ = down;
  if (down) return;
  for (size_t note = 0; note < sustained_.size(); ++note)
    if (sustained_[note]) NoteOff(static_cast<int>(note));
  sustained_.reset();
}

}  // namespace audio
