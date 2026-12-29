#include <juce_audio_processors/juce_audio_processors.h>

#include "domains/media/apps/squish/editor.h"
#include "domains/media/apps/squish/parameters.h"
#include "domains/media/libs/audio/dsp/compressor.h"
#include "domains/media/libs/audio/plugin/effect.h"

namespace squish {
namespace {

class Processor final : public audio::Effect {
 public:
  Processor() : Effect("Squish", CreateParameters(), FactorySounds(), Sidechain::kOptional) {}

  double getTailLengthSeconds() const override { return 0.0; }
  juce::AudioProcessorEditor* createEditor() override {
    return CreateEditor(state(), presets(), meter_).release();
  }

 private:
  int Prepare(float sample_rate) override {
    compressor_.Prepare(sample_rate);
    return 0;
  }
  void Silence() override { compressor_.Reset(); }
  void Process(const audio::Block& block) override {
    audio::CompressorSettings settings = reader_.Read();
    settings.bypassed = block.bypassed;
    meter_.Add(compressor_.Process(settings, block.left, block.right, block.side_left,
                                   block.side_right, block.samples),
               block.side_left != nullptr);
  }

  const SettingsReader reader_{state()};
  audio::Compressor compressor_;
  Meter meter_;
};

}  // namespace
}  // namespace squish

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new squish::Processor; }
