#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <atomic>

#include "domains/media/apps/moonquake/chances.h"
#include "domains/media/apps/moonquake/editor.h"
#include "domains/media/apps/moonquake/factory_sounds.h"
#include "domains/media/apps/moonquake/kick.h"
#include "domains/media/apps/moonquake/parameters.h"
#include "domains/media/apps/moonquake/scope.h"
#include "domains/media/libs/audio/plugin/instrument.h"

namespace moonquake {
namespace {

class Processor final : public audio::Instrument {
 public:
  Processor() : Instrument("Moonquake", CreateParameters(), FactorySounds(), NewSounds()) {}

  // Of a hit from now, or of the one that is sounding if that has longer to go.
  double getTailLengthSeconds() const override {
    return std::max(Length(reader_.Read()), left_.load());
  }
  juce::AudioProcessorEditor* createEditor() override {
    return CreateEditor(state(), presets(), struck_).release();
  }

 private:
  void Prepare(float sample_rate) override {
    kick_.Prepare(sample_rate);
    struck_.seconds = -1.0f;
    left_ = 0.0f;
  }
  void Silence() override {
    kick_.Silence();
    struck_.seconds = -1.0f;
    left_ = 0.0f;
  }
  void StartBlock() override { patch_ = reader_.Read(); }
  void Render(float* out, int samples) override {
    for (int i = 0; i < samples; ++i) out[i] = kick_.Next(patch_.level_db);
    struck_.seconds = kick_.idle() ? -1.0f : kick_.seconds();
    left_ = kick_.left();
  }
  void NoteOn(int note, float velocity) override {
    kick_.Strike(patch_, {note, velocity});
    struck_.note = note;
    struck_.velocity = velocity;
  }
  // A hit plays out, however short the note.
  void NoteOff(int) override {}
  void ReleaseAll() override {}
  void Bend(float semitones) override { kick_.Bend(semitones); }

  const PatchReader reader_{state()};
  Patch patch_;  // For the block being played.
  Kick kick_;
  Struck struck_;                  // For the editor to draw.
  std::atomic<float> left_{0.0f};  // Of the hit, for any thread to ask.
};

}  // namespace
}  // namespace moonquake

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new moonquake::Processor; }
