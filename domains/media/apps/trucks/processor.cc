#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <atomic>

#include "domains/media/apps/trucks/chances.h"
#include "domains/media/apps/trucks/editor.h"
#include "domains/media/apps/trucks/factory_sounds.h"
#include "domains/media/apps/trucks/parameters.h"
#include "domains/media/apps/trucks/ramps.h"
#include "domains/media/apps/trucks/synth.h"
#include "domains/media/libs/audio/plugin/instrument.h"

namespace trucks {
namespace {

class Processor final : public audio::Instrument {
 public:
  Processor() : Instrument("Trucks", CreateParameters(), FactorySounds(), NewSounds()) {}

  double getTailLengthSeconds() const override {
    // Of a hit that starts now, or of those that play on as they were struck.
    return static_cast<double>(std::max(Length(reader_.Read()), remaining_.load()));
  }
  juce::AudioProcessorEditor* createEditor() override {
    return CreateEditor(state(), presets(), played_, picked_).release();
  }

 private:
  void Prepare(float sample_rate) override {
    synth_.Prepare(sample_rate);
    Show();
  }
  void Silence() override {
    synth_.Silence();
    Show();
  }
  void StartBlock() override {
    patch_ = reader_.Read();
    synth_.Follow(song(), patch_);
  }
  void Render(float* out, int samples) override {
    for (int i = 0; i < samples; ++i) {
      const Frame frame = synth_.Next(patch_);
      out[i] = (frame.left + frame.right) / 2.0f;
    }
    Show();
  }
  void RenderStereo(float* left, float* right, int samples) override {
    for (int i = 0; i < samples; ++i) {
      const Frame frame = synth_.Next(patch_);
      left[i] = frame.left;
      right[i] = frame.right;
    }
    Show();
  }
  void NoteOn(int note, float velocity) override { synth_.NoteOn(note, velocity); }
  void NoteOff(int note) override { synth_.NoteOff(note); }
  void ReleaseAll() override { synth_.ReleaseAll(); }
  void Bend(float semitones) override { synth_.Bend(semitones); }

  // For the other threads.
  void Show() {
    remaining_.store(synth_.Remaining(patch_), std::memory_order_relaxed);
    const Voice& voice = synth_.newest();
    played_.store(voice.idle() ? -1.0f : voice.seconds(), std::memory_order_relaxed);
  }

  const PatchReader reader_{state()};
  Patch patch_;  // For the block being played.
  Synth synth_;
  std::atomic<float> remaining_{0.0f};  // Seconds.
  Played played_{-1.0f};                // For the editor to draw.
  size_t picked_ = kNoise;
};

}  // namespace
}  // namespace trucks

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new trucks::Processor; }
