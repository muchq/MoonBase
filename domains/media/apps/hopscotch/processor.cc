#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <atomic>

#include "domains/media/apps/hopscotch/editor.h"
#include "domains/media/apps/hopscotch/parameters.h"
#include "domains/media/libs/audio/dsp/delay.h"
#include "domains/media/libs/audio/plugin/effect.h"

namespace hopscotch {
namespace {

class Processor final : public audio::Effect {
 public:
  Processor() : Effect("Hopscotch", CreateParameters(), FactorySounds()) {}

  double getTailLengthSeconds() const override {
    audio::DelaySettings settings = reader_.Read(meter_.song());
    // The host can change the tempo without a word until the next block, so leave room for any.
    if (reader_.synced()) settings.time_s = audio::Delay::kLongest;
    return audio::Delay::TailAfterAChange(settings, behind_s_);
  }
  juce::AudioProcessorEditor* createEditor() override {
    return CreateEditor(state(), presets(), meter_).release();
  }

 private:
  int Prepare(float sample_rate) override {
    delay_.Prepare(sample_rate);
    behind_s_ = 0.0f;
    return 0;
  }
  void Silence() override { delay_.Reset(); }
  void Process(const audio::Block& block) override {
    meter_.Add(block.bypassed ? 0.0f : std::max(Peak(block.left, block), Peak(block.right, block)),
               song());
    audio::DelaySettings settings = reader_.Read(song());
    settings.bypassed = block.bypassed;
    delay_.Process(settings, block.left, block.right, block.samples);
    behind_s_ = delay_.behind_s();
  }

  static float Peak(const float* side, const audio::Block& block) {
    if (side == nullptr || block.samples == 0) return 0.0f;
    const auto range = juce::FloatVectorOperations::findMinAndMax(side, block.samples);
    return std::max(-range.getStart(), range.getEnd());
  }

  const SettingsReader reader_{state()};
  audio::Delay delay_;
  std::atomic<float> behind_s_{0.0f};  // As of the last block, for any thread.
  Meter meter_;
};

}  // namespace
}  // namespace hopscotch

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new hopscotch::Processor; }
