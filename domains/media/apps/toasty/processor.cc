#include <juce_audio_processors/juce_audio_processors.h>

#include "domains/media/apps/toasty/editor.h"
#include "domains/media/apps/toasty/parameters.h"
#include "domains/media/libs/audio/dsp/overdrive.h"
#include "domains/media/libs/audio/plugin/effect.h"

namespace toasty {
namespace {

class Processor final : public audio::Effect {
 public:
  Processor() : Effect("Toasty", CreateParameters(), FactorySounds()) {}

  double getTailLengthSeconds() const override { return audio::Overdrive::tail_seconds(); }
  juce::AudioProcessorEditor* createEditor() override {
    return CreateEditor(state(), presets(), meter_).release();
  }

 private:
  int Prepare(float sample_rate) override {
    overdrive_.Prepare(sample_rate);
    return audio::Overdrive::latency();
  }
  void Silence() override { overdrive_.Reset(); }
  void Process(const audio::Block& block) override {
    audio::OverdriveSettings settings = reader_.Read();
    settings.bypassed = block.bypassed;
    meter_.Add(overdrive_.Process(settings, block.left, block.right, block.samples),
               block.bypassed);
  }

  const SettingsReader reader_{state()};
  audio::Overdrive overdrive_;
  Meter meter_;
};

}  // namespace
}  // namespace toasty

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new toasty::Processor; }
