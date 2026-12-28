#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <cmath>

#include "domains/media/apps/moonroof/editor.h"
#include "domains/media/apps/moonroof/factory_sounds.h"
#include "domains/media/apps/moonroof/meter.h"
#include "domains/media/apps/moonroof/parameters.h"
#include "domains/media/libs/audio/dsp/limiter.h"
#include "domains/media/libs/audio/plugin/effect.h"

namespace moonroof {
namespace {

class Processor final : public audio::Effect {
 public:
  Processor() : Effect("Moonroof", CreateParameters(), FactorySounds()) {}

  juce::AudioProcessorEditor* createEditor() override {
    return CreateEditor(state(), presets(), meter_).release();
  }

 private:
  int Prepare(float sample_rate) override {
    limiter_.Prepare(sample_rate);
    meter_.Prepare(sample_rate);
    return limiter_.latency();
  }
  void Silence() override { limiter_.Reset(); }
  void StartBlock() override { limiter_.Follow(reader_.Read()); }
  void Process(float* left, float* right, int samples) override {
    for (int i = 0; i < samples; ++i) {
      const auto out = limiter_.Next({left[i], right[i]});
      left[i] = out[0];
      right[i] = out[1];
      meter_.Add({std::max(std::abs(out[0]), std::abs(out[1])), limiter_.reduction_db()});
    }
  }

  const SettingsReader reader_{state()};
  audio::Limiter limiter_;
  Meter meter_;  // For the editor to draw.
};

}  // namespace
}  // namespace moonroof

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new moonroof::Processor; }
