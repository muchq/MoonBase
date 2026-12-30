#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#include "domains/media/apps/moono/factory_sounds.h"
#include "domains/media/apps/moono/parameters.h"
#include "domains/media/libs/audio/presets/presets.h"

namespace moono {
namespace {

constexpr int kRate = 48000;
constexpr int kLength = kRate * 6 / 5;
constexpr int kEvery = 61;  // Keeps the recording small. A change lasts longer than this.

// A phrase with a slide, a bend and a tail, and maybe a turn of the mod wheel. `halfway`
// happens as it plays.
std::vector<float> Play(juce::AudioProcessor& plugin, bool wheel,
                        const std::function<void()>& halfway) {
  juce::MidiBuffer midi;
  if (wheel) midi.addEvent(juce::MidiMessage::controllerEvent(1, 1, 64), kRate / 10);
  midi.addEvent(juce::MidiMessage::noteOn(1, 45, juce::uint8{100}), 0);
  midi.addEvent(juce::MidiMessage::noteOn(1, 57, juce::uint8{127}), kRate * 3 / 10);
  midi.addEvent(juce::MidiMessage::noteOff(1, 57), kRate / 2);
  midi.addEvent(juce::MidiMessage::pitchWheel(1, 12000), kRate * 6 / 10);
  midi.addEvent(juce::MidiMessage::noteOff(1, 45), kRate * 8 / 10);
  plugin.prepareToPlay(kRate, kLength / 2);
  std::vector<float> out;
  for (int half = 0; half < 2; ++half) {
    if (half == 1) halfway();
    juce::AudioBuffer<float> audio(1, kLength / 2);
    juce::MidiBuffer now;
    now.addEvents(midi, half * kLength / 2, kLength / 2, -half * kLength / 2);
    plugin.processBlock(audio, now);
    out.insert(out.end(), audio.getReadPointer(0), audio.getReadPointer(0) + kLength / 2);
  }
  return out;
}

std::vector<std::int16_t> Recorded() {
  std::ifstream file(std::getenv("RECORDING"), std::ios::binary);
  const std::string bytes{std::istreambuf_iterator<char>(file), {}};
  std::vector<std::int16_t> samples;
  for (size_t i = 0; i + 1 < bytes.size(); i += 2)
    samples.push_back(static_cast<std::int16_t>(static_cast<std::uint8_t>(bytes[i]) |
                                                static_cast<std::uint8_t>(bytes[i + 1]) << 8));
  return samples;
}

// Every built-in sound, and one with everything routed, against a recording.
// When a sound is meant to change, README.md says how to record it again.
TEST(SoundsTest, EverySoundIsAsRecorded) {
  const juce::ScopedJuceInitialiser_GUI juce;
  juce::AudioProcessorGraph host;
  juce::AudioProcessorValueTreeState state(host, nullptr, "Moono", CreateParameters());
  audio::Presets presets(state, FactorySounds(), juce::File("/nonexistent"));
  const auto recorded = Recorded();
  const std::string outputs = std::getenv("TEST_UNDECLARED_OUTPUTS_DIR");
  std::ofstream recording(outputs + "/sounds.s16", std::ios::binary);

  size_t at = 0;
  const auto check = [&](const juce::String& name, bool reroute = false) {
    const std::unique_ptr<juce::AudioProcessor> plugin(createPluginFilter());
    juce::MemoryBlock session;
    juce::AudioProcessor::copyXmlToBinary(*presets.Session(), session);
    plugin->setStateInformation(session.getData(), static_cast<int>(session.getSize()));
    const auto out = Play(*plugin, reroute, [&] {
      if (!reroute) return;
      for (auto* parameter : plugin->getParameters())
        if (parameter->getName(64).contains(" to ")) parameter->setValueNotifyingHost(0.4f);
    });
    float worst = 0.0f;
    ASSERT_TRUE(std::ranges::all_of(out, [](float s) { return std::isfinite(s); })) << name;
    for (size_t i = 0; i < out.size(); i += kEvery, ++at) {
      const auto sample = static_cast<std::int16_t>(std::lround(out[i] * 32767.0f));
      recording.put(static_cast<char>(sample & 0xff)).put(static_cast<char>(sample >> 8));
      const float before =
          at < recorded.size() ? static_cast<float>(recorded[at]) / 32767.0f : 9.0f;
      worst = std::max(worst, std::abs(out[i] - before));
    }
    // Room for another machine's rounding, and nothing you could hear.
    EXPECT_LT(worst, 0.002f) << name;
  };

  for (const auto& preset : presets.All()) {
    ASSERT_TRUE(presets.Load(preset));
    check(preset.name);
  }
  ASSERT_TRUE(presets.Load({"Rubber Bass", true}));
  for (const Source& source : kSources)
    for (const Route& route : kRoutes)
      state.getParameter(route.ids[source.index])->setValueNotifyingHost(0.65f);
  check("everything routed, and then the other way", true);
  EXPECT_EQ(at, recorded.size());
}

}  // namespace
}  // namespace moono
