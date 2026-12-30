#include <juce_audio_processors/juce_audio_processors.h>

#include "domains/media/apps/moono/chances.h"
#include "domains/media/apps/moono/editor.h"
#include "domains/media/apps/moono/factory_sounds.h"
#include "domains/media/apps/moono/parameters.h"
#include "domains/media/apps/moono/voice.h"
#include "domains/media/libs/audio/plugin/fx.h"
#include "domains/media/libs/audio/plugin/instrument.h"

namespace moono {
namespace {

class Processor final : public audio::Instrument {
 public:
  Processor() : Instrument("Moono", CreateParameters(), FactorySounds(), NewSounds()) {}

  double getTailLengthSeconds() const override { return reader_.Read().release_s + fx_.Tail(); }
  juce::AudioProcessorEditor* createEditor() override {
    return CreateEditor(state(), presets(), moons_).release();
  }

 private:
  void Prepare(float sample_rate) override {
    voice_.Prepare(sample_rate);
    fx_.Prepare(sample_rate);
  }
  void Silence() override {
    voice_.Silence();
    fx_.Silence();
  }
  void StartBlock() override {
    patch_ = reader_.Read();
    voice_.Follow(song(), patch_.lfo_sync);
    fx_.StartBlock(song());
  }
  void Render(float* out, int samples) override {
    Speak(out, samples);
    fx_.Process(out, nullptr, samples);
  }
  void RenderStereo(float* left, float* right, int samples) override {
    Speak(left, samples);
    juce::FloatVectorOperations::copy(right, left, samples);
    fx_.Process(left, right, samples);
  }
  void NoteOn(int note, float velocity) override {
    voice_.NoteOn(note, velocity, patch_.glide_always, patch_.retrigger);
  }
  void NoteOff(int note) override { voice_.NoteOff(note); }
  void ReleaseAll() override { voice_.ReleaseAll(); }
  void Bend(float semitones) override { voice_.Bend(semitones); }
  void Wheel(float amount) override { voice_.Wheel(amount); }

  void Speak(float* out, int samples) {
    for (int i = 0; i < samples; ++i) out[i] = voice_.Next(patch_);
    moons_.phase.store(voice_.lfo_phase(), std::memory_order_relaxed);
  }

  const PatchReader reader_{state()};
  Patch patch_;  // For the block being played.
  Voice voice_;
  audio::Fx fx_{state()};
  audio::Moons moons_;  // For the editor to draw.
};

}  // namespace
}  // namespace moono

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new moono::Processor; }
