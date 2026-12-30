#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>

#include "domains/media/apps/billionaire/chances.h"
#include "domains/media/apps/billionaire/editor.h"
#include "domains/media/apps/billionaire/factory_sounds.h"
#include "domains/media/apps/billionaire/parameters.h"
#include "domains/media/apps/billionaire/scene.h"
#include "domains/media/apps/billionaire/synth.h"
#include "domains/media/libs/audio/plugin/fx.h"
#include "domains/media/libs/audio/plugin/instrument.h"

namespace billionaire {
namespace {

class Processor final : public audio::Instrument {
 public:
  Processor() : Instrument("Billionaire", CreateParameters(), FactorySounds(), NewSounds()) {}

  // Whatever is heard and rings longest, and then the effects.
  double getTailLengthSeconds() const override {
    const Patch patch = reader_.Read();
    float longest = 0.0f;
    for (size_t i = 0; i < kOperators; ++i)
      if (patch.wiring().heard[i])
        longest = std::max(longest, patch.operators[i].contour.release_s);
    return static_cast<double>(longest) + fx_.Tail();
  }
  juce::AudioProcessorEditor* createEditor() override {
    return CreateEditor(state(), presets(), light_, picked_).release();
  }

 private:
  void Prepare(float sample_rate) override {
    synth_.Prepare(sample_rate);
    fx_.Prepare(sample_rate);
  }
  void Silence() override {
    synth_.Silence();
    fx_.Silence();
    Shine();
  }
  void StartBlock() override {
    patch_ = reader_.Read();
    synth_.Follow(song(), patch_);
    fx_.StartBlock(song());
  }
  void Render(float* out, int samples) override {
    std::generate_n(out, samples, [&] {
      const Frame frame = synth_.Next(patch_);
      return (frame.left + frame.right) / 2.0f;
    });
    fx_.Process(out, nullptr, samples);
    Shine();
  }
  void RenderStereo(float* left, float* right, int samples) override {
    for (int i = 0; i < samples; ++i) {
      const Frame frame = synth_.Next(patch_);
      left[i] = frame.left;
      right[i] = frame.right;
    }
    fx_.Process(left, right, samples);
    Shine();
  }
  void NoteOn(int note, float velocity) override { synth_.NoteOn(note, velocity); }
  void NoteOff(int note) override { synth_.NoteOff(note); }
  void ReleaseAll() override { synth_.ReleaseAll(); }
  void Bend(float semitones) override { synth_.Bend(semitones); }

  void Shine() {
    const Voice& voice = synth_.newest();
    for (size_t i = 0; i < kOperators; ++i)
      light_[i].store(voice.idle() ? 0.0f : voice.levels()[i], std::memory_order_relaxed);
  }

  const PatchReader reader_{state()};
  Patch patch_;  // For the block being played.
  Synth synth_;
  audio::Fx fx_{state()};
  Light light_{};  // For the editor to draw.
  size_t picked_ = 0;
};

}  // namespace
}  // namespace billionaire

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new billionaire::Processor; }
