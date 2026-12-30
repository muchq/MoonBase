#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <array>
#include <atomic>

#include "domains/media/apps/magpie/chances.h"
#include "domains/media/apps/magpie/deck.h"
#include "domains/media/apps/magpie/editor.h"
#include "domains/media/apps/magpie/factory_sounds.h"
#include "domains/media/apps/magpie/parameters.h"
#include "domains/media/apps/magpie/synth.h"
#include "domains/media/libs/audio/plugin/instrument.h"

namespace magpie {
namespace {

class Processor final : public audio::Instrument {
 public:
  Processor() : Instrument("Magpie", CreateParameters(), FactorySounds(), NewSounds()) {}

  double getTailLengthSeconds() const override {
    const Patch patch = reader_.Slowest();
    return static_cast<double>(patch.envelope.release_s) +
           Effects::Tail(patch.effects, echo_behind_s_);
  }
  juce::AudioProcessorEditor* createEditor() override {
    return CreateEditor(state(), presets(), deck_).release();
  }

 private:
  void Prepare(float sample_rate) override {
    synth_.Prepare(sample_rate);
    echo_behind_s_ = 0.0f;
  }
  void Silence() override {
    synth_.Silence();
    echo_behind_s_ = 0.0f;
  }
  void StartBlock() override {
    patch_ = reader_.Read(song());
    synth_.Use(deck_.Take());
  }
  void Render(float* out, int samples) override {
    std::array<float, 256> right;
    for (int done = 0; done < samples;) {
      const int count = std::min(samples - done, static_cast<int>(right.size()));
      RenderStereo(out + done, right.data(), count);
      for (int i = 0; i < count; ++i)
        out[done + i] = (out[done + i] + right[static_cast<size_t>(i)]) / 2.0f;
      done += count;
    }
  }
  void RenderStereo(float* left, float* right, int samples) override {
    synth_.Render(patch_, left, right, samples);
    deck_.place.store(synth_.place(), std::memory_order_relaxed);
    echo_behind_s_ = synth_.echo_behind_s();
  }
  void NoteOn(int note, float velocity) override { synth_.NoteOn(note, velocity); }
  void NoteOff(int note) override { synth_.NoteOff(note); }
  void ReleaseAll() override { synth_.ReleaseAll(); }
  void Bend(float semitones) override { synth_.Bend(semitones); }
  void Wheel(float amount) override { synth_.Wheel(amount); }

  const PatchReader reader_{state()};
  Patch patch_;  // For the block being played.
  Deck deck_{presets()};
  Synth synth_;
  std::atomic<float> echo_behind_s_{0.0f};  // As of the last block, for any thread.
};

}  // namespace
}  // namespace magpie

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new magpie::Processor; }
