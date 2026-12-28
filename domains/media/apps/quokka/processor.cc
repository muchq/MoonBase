#include <juce_audio_processors/juce_audio_processors.h>

#include "domains/media/apps/quokka/editor.h"
#include "domains/media/apps/quokka/parameters.h"
#include "domains/media/libs/audio/dsp/limiter.h"
#include "domains/media/libs/audio/plugin/effect.h"

namespace quokka {
namespace {

class Processor final : public audio::Effect {
 public:
  Processor() : Effect("Quokka", CreateParameters(), FactorySounds()) {}

  // The host knows how late the sound is, and there is nothing after that.
  double getTailLengthSeconds() const override { return 0.0; }
  juce::AudioProcessorEditor* createEditor() override {
    return CreateEditor(state(), presets(), meter_).release();
  }

 private:
  int Prepare(float sample_rate) override {
    limiter_.Prepare(sample_rate);
    return limiter_.latency();
  }
  void Silence() override { limiter_.Reset(); }
  void Process(float* left, float* right, int samples, bool bypassed) override {
    audio::LimiterSettings settings = reader_.Read();
    settings.bypassed = bypassed;
    meter_.Add(limiter_.Process(settings, left, right, samples));
  }

  const SettingsReader reader_{state()};
  audio::Limiter limiter_;
  Meter meter_;
};

}  // namespace
}  // namespace quokka

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new quokka::Processor; }
