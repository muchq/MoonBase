#include <juce_audio_processors/juce_audio_processors.h>

#include "domains/media/apps/panini/editor.h"
#include "domains/media/apps/panini/parameters.h"
#include "domains/media/libs/audio/dsp/equalizer.h"
#include "domains/media/libs/audio/dsp/spectrum.h"
#include "domains/media/libs/audio/plugin/effect.h"

namespace panini {
namespace {

class Processor final : public audio::Effect {
 public:
  Processor() : Effect("Panini", CreateParameters(), FactorySounds()) {}

  double getTailLengthSeconds() const override {
    const double rate = getSampleRate();
    return audio::Equalizer::Tail(reader_.Read(), rate > 0.0 ? static_cast<float>(rate) : 48000.0f);
  }
  juce::AudioProcessorEditor* createEditor() override {
    return CreateEditor(state(), presets(), recent_, moves_).release();
  }

 private:
  int Prepare(float sample_rate) override {
    equalizer_.Prepare(sample_rate);
    return 0;
  }
  void Silence() override {
    equalizer_.Reset();
    Show();
  }
  void Process(const audio::Block& block) override {
    audio::EqualizerSettings settings = reader_.Read();
    settings.bypassed = block.bypassed;
    equalizer_.Process(settings, block.left, block.right, block.samples);
    Show();
    recent_.Add(block.left, block.right, block.samples);
  }
  void Show() {
    for (size_t i = 0; i < moves_.size(); ++i)
      moves_[i].store(equalizer_.MovedDb(i), std::memory_order_relaxed);
  }

  const SettingsReader reader_{state()};
  audio::Equalizer equalizer_;
  audio::Recent recent_;
  Moves moves_{};
};

}  // namespace
}  // namespace panini

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new panini::Processor; }
