#include "domains/media/libs/audio/plugin/effect.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace audio {
namespace {

constexpr float kFade = 0.01f;  // Seconds, into a bypass or out of it.

}  // namespace

Effect::Effect(const juce::String& name,
               juce::AudioProcessorValueTreeState::ParameterLayout parameters,
               const std::vector<FactorySound>& factory)
    : Plugin(BusesProperties()
                 .withInput("Input", juce::AudioChannelSet::stereo())
                 .withOutput("Output", juce::AudioChannelSet::stereo()),
             name, std::move(parameters), factory) {}

bool Effect::isBusesLayoutSupported(const BusesLayout& layout) const {
  const auto out = layout.getMainOutputChannelSet();
  return (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo()) &&
         layout.getMainInputChannelSet() == out;
}

void Effect::prepareToPlay(double sample_rate, int) {
  const int latency = Prepare(static_cast<float>(sample_rate));
  setLatencySamples(latency);
  delay_.resize(static_cast<size_t>(latency));
  fade_ = 1.0f / (kFade * static_cast<float>(sample_rate));
  reset();
}

void Effect::reset() {
  Silence();
  std::ranges::fill(delay_, std::array<float, 2>{});
  next_ = 0;
}

double Effect::getTailLengthSeconds() const {
  return getSampleRate() > 0.0 ? getLatencySamples() / getSampleRate() : 0.0;
}

void Effect::Play(juce::AudioBuffer<float>& audio, bool bypassed) {
  const juce::ScopedNoDenormals no_denormals;
  const int channels = std::min(audio.getNumChannels(), 2);
  if (channels == 0) return;
  StartBlock();
  for (int start = 0; start < audio.getNumSamples(); start += kMost) {
    const int samples = std::min(audio.getNumSamples() - start, kMost);
    const auto count = static_cast<size_t>(samples);
    for (size_t side = 0; side < 2; ++side) {
      const float* const in =
          audio.getReadPointer(std::min(static_cast<int>(side), channels - 1), start);
      std::transform(in, in + count, wet_[side].begin(),
                     [](float s) { return std::isfinite(s) ? s : 0.0f; });
    }
    dry_ = wet_;
    if (!delay_.empty()) {
      for (size_t i = 0; i < count; ++i) {
        for (size_t side = 0; side < 2; ++side) std::swap(dry_[side][i], delay_[next_][side]);
        next_ = (next_ + 1) % delay_.size();
      }
    }
    Process(wet_[0].data(), wet_[1].data(), samples);
    for (size_t i = 0; i < count; ++i) {
      share_ = std::clamp(share_ + (bypassed ? -fade_ : fade_), 0.0f, 1.0f);
      for (int c = 0; c < channels; ++c) {
        const auto side = static_cast<size_t>(c);
        // Exactly one or the other at either end.
        audio.setSample(c, start + static_cast<int>(i),
                        share_ * wet_[side][i] + (1.0f - share_) * dry_[side][i]);
      }
    }
  }
}

}  // namespace audio
