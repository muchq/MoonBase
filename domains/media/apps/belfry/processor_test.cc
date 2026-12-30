#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <cmath>
#include <vector>

#include "domains/media/apps/belfry/parameters.h"
#include "domains/media/libs/audio/dsp/reverb.h"
#include "domains/media/libs/audio/plugin/effect.h"
#include "domains/media/libs/audio/testing/plugin_test.h"
#include "domains/media/libs/audio/testing/signal.h"

namespace belfry {
namespace {

constexpr int kRate = audio::testing::kRate;

// Only the parameters, where a test can read them as the sound does.
class Bare final : public audio::Effect {
 public:
  Bare() : Effect("Bare", CreateParameters(), FactorySounds()) {}
  using Effect::state;
  double getTailLengthSeconds() const override { return 0.0; }
  juce::AudioProcessorEditor* createEditor() override { return nullptr; }

 private:
  int Prepare(float) override { return 0; }
  void Silence() override {}
  void Process(const audio::Block&) override {}
};

// Through the plug-in as a host has it.
class ProcessorTest : public audio::testing::PluginTest {
 protected:
  void Set(const char* id, float value) {
    auto& parameter = Parameter(id);
    parameter.setValueNotifyingHost(parameter.convertTo0to1(value));
  }

  // In blocks of 512, alike on both sides. Returns the left.
  std::vector<float> Play(const std::vector<float>& in, bool bypassed = false) {
    std::vector<float> out;
    juce::MidiBuffer midi;
    for (size_t at = 0; at < in.size(); at += 512) {
      const auto samples = static_cast<int>(std::min<size_t>(512, in.size() - at));
      juce::AudioBuffer<float> audio(2, samples);
      for (int c = 0; c < 2; ++c) audio.copyFrom(c, 0, in.data() + at, samples);
      bypassed ? plugin->processBlockBypassed(audio, midi) : plugin->processBlock(audio, midi);
      out.insert(out.end(), audio.getReadPointer(0), audio.getReadPointer(0) + samples);
    }
    return out;
  }
  static std::vector<float> Noise(size_t samples) {
    juce::Random random(1);
    std::vector<float> noise(samples);
    for (float& s : noise) s = 0.3f * (2.0f * random.nextFloat() - 1.0f);
    return noise;
  }
};

TEST_F(ProcessorTest, TheTailRingsForAsLongAsTheHostIsTold) {
  Set(id::kMix, 1.0f);
  Set(id::kDecay, 1.0f);
  const double tail = plugin->getTailLengthSeconds();
  EXPECT_NEAR(tail, audio::Reverb::Tail({.decay_s = 1.0f}), 1e-3);
  Play(Noise(kRate));
  const auto out = Play(std::vector<float>(static_cast<size_t>((tail + 0.1) * kRate)));
  const auto end = out.end() - kRate / 10;
  EXPECT_GT(audio::testing::Peak({out.begin(), out.begin() + kRate / 2}), 0.03f);
  EXPECT_LT(audio::testing::Peak({end, out.end()}), 1e-4f);
  Set(id::kDecay, 30.0f);
  EXPECT_GT(plugin->getTailLengthSeconds(), 40.0) << "Before the next block";
}

TEST_F(ProcessorTest, NothingComesOutLate) { EXPECT_EQ(plugin->getLatencySamples(), 0); }

// The tail goes on where nobody hears it, so there is no hole when the bypass ends.
TEST_F(ProcessorTest, ABypassOnlyHidesTheTail) {
  Set(id::kMix, 1.0f);
  Play(Noise(kRate));
  const auto hidden = Play(std::vector<float>(kRate / 4), true);
  EXPECT_LT(audio::testing::Peak({hidden.end() - 512, hidden.end()}), 1e-4f);
  EXPECT_GT(audio::testing::Peak(Play(std::vector<float>(kRate / 4))), 0.01f);
}

TEST_F(ProcessorTest, EachKnobSetsWhatItSays) {
  Bare bare;
  auto& state = bare.state();
  const SettingsReader reader(state);
  const auto set = [&](const char* id, float value) {
    auto& parameter = *state.getParameter(id);
    parameter.setValueNotifyingHost(parameter.convertTo0to1(value));
  };
  EXPECT_EQ(reader.Read().flight, 0.0f) << "The bats are asleep to begin with";
  set(id::kSize, 20.0f);
  set(id::kDecay, 4.0f);
  set(id::kPreDelay, 0.1f);
  set(id::kDamping, 0.7f);
  set(id::kLowCut, 150.0f);
  set(id::kFlutter, 0.6f);
  set(id::kBats, 0.9f);
  set(id::kWidth, 0.3f);
  set(id::kMix, 0.2f);
  const auto now = reader.Read();
  EXPECT_NEAR(now.size_m, 20.0f, 1e-3f);
  EXPECT_NEAR(now.decay_s, 4.0f, 1e-3f);
  EXPECT_NEAR(now.pre_delay_s, 0.1f, 1e-4f);
  EXPECT_NEAR(now.damping, 0.7f, 1e-3f);
  EXPECT_NEAR(now.low_cut_hz, 150.0f, 0.01f);
  EXPECT_NEAR(now.flutter, 0.6f, 1e-3f);
  EXPECT_NEAR(now.flight, 0.9f, 1e-3f);
  EXPECT_NEAR(now.width, 0.3f, 1e-3f);
  EXPECT_NEAR(now.mix, 0.2f, 1e-3f);
  set(id::kLowCut, 20.0f);
  EXPECT_EQ(reader.Read().low_cut_hz, 0.0f) << "Off";
}

TEST_F(ProcessorTest, ReadingsKeepWhatMatters) {
  const auto reads = [&](const char* id, float value) {
    Set(id, value);
    return Parameter(id).getCurrentValueAsText();
  };
  EXPECT_EQ(reads(id::kSize, 3.0f), "3.0 m");
  EXPECT_EQ(reads(id::kSize, 40.0f), "40 m");
  EXPECT_EQ(reads(id::kDecay, 0.3f), "300 ms");
  EXPECT_EQ(reads(id::kDecay, 30.0f), "30.00 s");
  EXPECT_EQ(reads(id::kPreDelay, 0.0f), "0 ms");
  EXPECT_EQ(reads(id::kLowCut, 20.0f), "Off");
  EXPECT_EQ(reads(id::kBats, 0.4f), "40%");
}

// So that stepping through them compares how they sound, and not how loud they are.
TEST_F(ProcessorTest, PresetsComeOutAboutAsLoudAsTheTrack) {
  const auto noise = Noise(8 * kRate);
  const auto loudness = [](const std::vector<float>& from) {
    double sum = 0.0;
    for (size_t i = from.size() / 2; i < from.size(); ++i) sum += from[i] * from[i];
    return 10.0 * std::log10(sum);
  };
  for (const auto& sound : FactorySounds()) {
    plugin.reset(createPluginFilter());
    plugin->prepareToPlay(kRate, 512);
    for (const auto& [id, value] : sound.settings) Set(id, value);
    EXPECT_NEAR(loudness(Play(noise)), loudness(noise), 6.0) << sound.name;
  }
}

}  // namespace
}  // namespace belfry
