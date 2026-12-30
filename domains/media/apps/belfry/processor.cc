#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>

#include "domains/media/apps/belfry/editor.h"
#include "domains/media/apps/belfry/parameters.h"
#include "domains/media/libs/audio/dsp/reverb.h"
#include "domains/media/libs/audio/plugin/effect.h"

namespace belfry {
namespace {

class Processor final : public audio::Effect {
 public:
  Processor() : Effect("Belfry", CreateParameters(), FactorySounds()) {}

  double getTailLengthSeconds() const override { return audio::Reverb::Tail(reader_.Read()); }
  juce::AudioProcessorEditor* createEditor() override {
    return CreateEditor(state(), presets(), meter_).release();
  }

 private:
  int Prepare(float sample_rate) override {
    reverb_.Prepare(sample_rate);
    return 0;
  }
  void Silence() override { reverb_.Reset(); }
  void Process(const audio::Block& block) override {
    meter_.Add(block.bypassed ? 0.0f : std::max(Peak(block.left, block), Peak(block.right, block)));
    audio::ReverbSettings settings = reader_.Read();
    settings.bypassed = block.bypassed;
    reverb_.Process(settings, block.left, block.right, block.samples);
  }

  static float Peak(const float* side, const audio::Block& block) {
    if (side == nullptr || block.samples == 0) return 0.0f;
    const auto range = juce::FloatVectorOperations::findMinAndMax(side, block.samples);
    return std::max(-range.getStart(), range.getEnd());
  }

  const SettingsReader reader_{state()};
  audio::Reverb reverb_;
  Meter meter_;
};

}  // namespace
}  // namespace belfry

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new belfry::Processor; }
