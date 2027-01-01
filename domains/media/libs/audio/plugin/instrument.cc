#include "domains/media/libs/audio/plugin/instrument.h"

#include <utility>

namespace audio {
namespace {

constexpr float kBendRange = 2.0f;  // Semitones, either way.

}  // namespace

Instrument::BusesProperties Instrument::Buses(const juce::StringArray& more_outputs) {
  auto buses = BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo());
  for (const auto& name : more_outputs) buses.addBus(false, name, juce::AudioChannelSet::mono());
  return buses;
}

Instrument::Instrument(const juce::String& name,
                       juce::AudioProcessorValueTreeState::ParameterLayout parameters,
                       const std::vector<FactorySound>& factory, Chances chances,
                       const juce::StringArray& more_outputs)
    : Plugin(Buses(more_outputs), name, std::move(parameters), factory, std::move(chances)),
      more_starts_(static_cast<size_t>(more_outputs.size())),
      more_(more_starts_.size()) {}

bool Instrument::isBusesLayoutSupported(const BusesLayout& layout) const {
  const auto mono = juce::AudioChannelSet::mono();
  for (int bus = 1; bus < layout.outputBuses.size(); ++bus)
    if (const auto& more = layout.outputBuses.getReference(bus); !more.isDisabled() && more != mono)
      return false;
  const auto out = layout.getMainOutputChannelSet();
  return out == mono || out == juce::AudioChannelSet::stereo();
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

  AskForTheSong();
  StartBlock();
  float* const left = audio.getWritePointer(0);
  // The channel after a mono sound belongs to another output.
  const bool stereo = audio.getNumChannels() > 1 && getMainBusNumOutputChannels() > 1;
  float* const right = stereo ? audio.getWritePointer(1) : nullptr;
  for (size_t i = 0; i < more_.size(); ++i) {
    const int bus = static_cast<int>(i) + 1;
    const int channel =
        getBus(false, bus)->isEnabled() ? getChannelIndexInProcessBlockBuffer(false, bus, 0) : -1;
    more_starts_[i] =
        channel >= 0 && channel < audio.getNumChannels() ? audio.getWritePointer(channel) : nullptr;
  }
  int sample = 0;
  const auto render_until = [&](int end) {
    if (end <= sample) return;
    if (right == nullptr) {
      Render(left + sample, end - sample);
    } else {
      RenderStereo(left + sample, right + sample, end - sample);
    }
    if (!more_.empty()) {
      for (size_t i = 0; i < more_.size(); ++i)
        more_[i] = more_starts_[i] != nullptr ? more_starts_[i] + sample : nullptr;
      RenderMore(more_, end - sample);
    }
    sample = end;
  };
  for (const auto event : midi) {
    render_until(juce::jmin(event.samplePosition, audio.getNumSamples()));
    // Everything handled is this short. Copying a longer message allocates.
    if (event.numBytes <= 3) Handle(event.getMessage());
  }
  render_until(audio.getNumSamples());
  if (producesMidi()) Send(midi);
}

// Plays on unheard, so that a key released during a bypass is released.
void Instrument::processBlockBypassed(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) {
  bypassed_ = true;
  processBlock(audio, midi);
  bypassed_ = false;
  audio.clear();
}

void Instrument::Handle(const juce::MidiMessage& message) {
  const auto note = static_cast<size_t>(message.getNoteNumber());
  if (message.isNoteOn()) {
    if (sustained_[note]) NoteOff(message.getNoteNumber());
    sustained_[note] = false;
    struck_[note] = ++strikes_;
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
  // The newest last, or a synth with one voice would go back to an older one as they end.
  while (sustained_.any()) {
    size_t oldest = 0;
    for (size_t note = 0; note < sustained_.size(); ++note)
      if (sustained_[note] && (!sustained_[oldest] || struck_[note] < struck_[oldest]))
        oldest = note;
    sustained_[oldest] = false;
    NoteOff(static_cast<int>(oldest));
  }
}

}  // namespace audio
