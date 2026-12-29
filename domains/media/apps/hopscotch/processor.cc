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
    // Hosts say the tempo only in a block. Until then, leave room for any.
    if (reader_.synced() && !played_) settings.time_s = audio::Delay::kLongest;
    return audio::Delay::Tail(settings);
  }
  juce::AudioProcessorEditor* createEditor() override {
    return CreateEditor(state(), presets(), meter_).release();
  }

 private:
  int Prepare(float sample_rate) override {
    delay_.Prepare(sample_rate);
    played_ = false;
    return 0;
  }
  void Silence() override { delay_.Reset(); }
  void Process(const audio::Block& block) override {
    meter_.Add(block.bypassed ? 0.0f : std::max(Peak(block.left, block), Peak(block.right, block)),
               song());
    played_ = true;
    audio::DelaySettings settings = reader_.Read(song());
    settings.bypassed = block.bypassed;
    delay_.Process(settings, block.left, block.right, block.samples);
  }

  static float Peak(const float* side, const audio::Block& block) {
    if (side == nullptr || block.samples == 0) return 0.0f;
    const auto range = juce::FloatVectorOperations::findMinAndMax(side, block.samples);
    return std::max(-range.getStart(), range.getEnd());
  }

  const SettingsReader reader_{state()};
  audio::Delay delay_;
  Meter meter_;
  std::atomic<bool> played_{false};  // Since the host last started.
};

}  // namespace
}  // namespace hopscotch

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new hopscotch::Processor; }
