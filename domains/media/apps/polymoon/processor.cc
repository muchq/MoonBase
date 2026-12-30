#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>

#include "domains/media/apps/polymoon/chances.h"
#include "domains/media/apps/polymoon/editor.h"
#include "domains/media/apps/polymoon/factory_sounds.h"
#include "domains/media/apps/polymoon/parameters.h"
#include "domains/media/apps/polymoon/synth.h"
#include "domains/media/libs/audio/plugin/fx.h"
#include "domains/media/libs/audio/plugin/instrument.h"

namespace polymoon {
namespace {

static_assert(Synth::kVoices <= audio::Moons::kMost);

class Processor final : public audio::Instrument {
 public:
  Processor() : Instrument("Polymoon", CreateParameters(), FactorySounds(), NewSounds()) {
    moons_.out = 0;  // Until a note plays.
  }

  double getTailLengthSeconds() const override {
    return reader_.Read().loudness.release_s + fx_.Tail();
  }
  juce::AudioProcessorEditor* createEditor() override {
    return CreateEditor(state(), presets(), moons_).release();
  }

 private:
  void Prepare(float sample_rate) override {
    synth_.Prepare(sample_rate);
    fx_.Prepare(sample_rate);
  }
  void Silence() override {
    synth_.Silence();
    fx_.Silence();
  }
  void StartBlock() override {
    patch_ = reader_.Read();
    synth_.Follow(song(), patch_.lfo_sync);
    fx_.StartBlock(song());
  }
  void Render(float* out, int samples) override {
    std::generate_n(out, samples, [&] {
      const Frame frame = synth_.Next(patch_);
      return (frame.left + frame.right) / 2.0f;
    });
    fx_.Process(out, nullptr, samples);
    MoveMoons();
  }
  void RenderStereo(float* left, float* right, int samples) override {
    for (int i = 0; i < samples; ++i) {
      const Frame frame = synth_.Next(patch_);
      left[i] = frame.left;
      right[i] = frame.right;
    }
    fx_.Process(left, right, samples);
    MoveMoons();
  }
  void NoteOn(int note, float velocity) override {
    synth_.NoteOn(note, velocity, patch_.retrigger);
  }
  void NoteOff(int note) override { synth_.NoteOff(note); }
  void ReleaseAll() override { synth_.ReleaseAll(); }
  void Bend(float semitones) override { synth_.Bend(semitones); }
  void Wheel(float amount) override { synth_.Wheel(amount); }

  void MoveMoons() {
    moons_.phase.store(synth_.lfo_phase(), std::memory_order_relaxed);
    moons_.out.store(synth_.sounding(), std::memory_order_relaxed);
  }

  const PatchReader reader_{state()};
  Patch patch_;  // For the block being played.
  Synth synth_;
  audio::Fx fx_{state()};
  audio::Moons moons_;  // For the editor to draw.
};

}  // namespace
}  // namespace polymoon

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new polymoon::Processor; }
