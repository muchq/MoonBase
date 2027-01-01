#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <cstddef>
#include <limits>
#include <span>

#include "domains/media/apps/multienvelope/bank.h"
#include "domains/media/apps/multienvelope/drawn.h"
#include "domains/media/apps/multienvelope/editor.h"
#include "domains/media/apps/multienvelope/parameters.h"
#include "domains/media/apps/multienvelope/scene.h"
#include "domains/media/apps/multienvelope/sender.h"
#include "domains/media/libs/audio/plugin/instrument.h"

namespace multienvelope {
namespace {

juce::StringArray Outputs() {
  juce::StringArray names;
  for (size_t i = 0; i < kOutputs; ++i) names.add(NameOf(i));
  return names;
}

// Notes play it, and it makes no sound. Every envelope and LFO goes out twice: as a signal, on
// an output of its own after the silent one, and as a MIDI controller on channel 1, for those
// that are given a number.
class Processor final : public audio::Instrument {
 public:
  Processor() : Instrument("MultiEnvelope", CreateParameters(), FactorySounds(), {}, Outputs()) {}

  bool producesMidi() const override { return true; }
  // An LFO never stops.
  double getTailLengthSeconds() const override { return std::numeric_limits<double>::infinity(); }
  juce::AudioProcessorEditor* createEditor() override {
    return CreateEditor(state(), presets(), drawn_, playing_, picked_).release();
  }

 private:
  void Prepare(float sample_rate) override {
    bank_.Prepare(sample_rate);
    sender_.Prepare(sample_rate);
  }
  void Silence() override {
    bank_.Reset();
    sender_.Reset();
  }
  void StartBlock() override {
    patch_ = reader_.Read();
    drawn_.Take(shapes_, shapes_seen_);
    bank_.StartBlock(patch_, shapes_, song());
    const auto controllers = reader_.Controllers();
    std::array<Route, kOutputs> routes;
    for (size_t i = 0; i < kOutputs; ++i) {
      routes[i] = {controllers[i], i >= kEnvelopes && !patch_.lfos[i - kEnvelopes].one_way};
    }
    sender_.StartBlock(routes);
  }
  void Render(float*, int) override {}
  void RenderMore(std::span<float* const> out, int samples) override {
    // Bypassed, it sends where everything rests.
    const Levels rest = bank_.Rest();
    for (int s = 0; s < samples; ++s) {
      const Levels& levels = bank_.Next();
      sender_.Next(bypassed() ? rest : levels);
      for (size_t i = 0; i < kOutputs; ++i)
        if (out[i] != nullptr) out[i][s] = levels[i];
    }
    for (size_t i = 0; i < kOutputs; ++i) {
      playing_.level[i] = bypassed() ? rest[i] : bank_.level(i);
      playing_.place[i] = i < kEnvelopes ? bank_.place(i) : bank_.phase(i - kEnvelopes);
    }
  }
  // Each change is 3 bytes, after 4 for its sample and 2 for its size.
  static_assert(Sender::kMost * (4 + 2 + 3) <= 2048, "Send would allocate");
  void Send(juce::MidiBuffer& midi) override {
    midi.clear();
    for (const auto& change : sender_.changes())
      midi.addEvent(juce::MidiMessage::controllerEvent(1, change.controller, change.value),
                    change.sample);
  }
  void NoteOn(int note, float) override { bank_.NoteOn(note); }
  void NoteOff(int note) override { bank_.NoteOff(note); }
  void ReleaseAll() override { bank_.ReleaseAll(); }
  void Bend(float) override {}

  const PatchReader reader_{state()};
  Drawn drawn_{presets()};
  Patch patch_;
  Shapes shapes_ = FreshShapes();
  int shapes_seen_ = 0;
  Bank bank_;
  Sender sender_;
  Playing playing_;
  size_t picked_ = 0;
};

}  // namespace
}  // namespace multienvelope

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new multienvelope::Processor; }
