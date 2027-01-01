#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <vector>

#include "domains/media/libs/engine/loader.h"

// What a DAW gets from the finished .vst3 that no other plug-in here gives it.
namespace multienvelope {
namespace {

constexpr int kRate = 48000, kBlock = 512;

class Vst3Test : public ::testing::Test {
 protected:
  void SetUp() override {
    const auto bundle =
        juce::File::getCurrentWorkingDirectory().getChildFile(std::getenv("BUNDLE"));
    format.findAllTypesForFile(found, bundle.getFullPathName());
    ASSERT_EQ(found.size(), 1);
    juce::String error;
    plugin = engine::Load(format, *found[0], kRate, kBlock, error);
    ASSERT_NE(plugin, nullptr) << error;
  }

  void Set(const juce::String& name, float value) {
    for (auto* parameter : engine::Automatable(*plugin))
      if (parameter->getName(64) == name) return parameter->setValue(value);
    FAIL() << "no parameter " << name;
  }

  const juce::ScopedJuceInitialiser_GUI juce_;
  juce::VST3PluginFormatHeadless format;
  juce::OwnedArray<juce::PluginDescription> found;
  std::unique_ptr<juce::AudioPluginInstance> plugin;
};

TEST_F(Vst3Test, AHostSeesAnOutputForEachEnvelopeAndLfo) {
  ASSERT_EQ(plugin->getBusCount(false), 9);
  EXPECT_EQ(plugin->getBus(false, 0)->getNumberOfChannels(), 2);
  EXPECT_EQ(plugin->getBus(false, 1)->getName(), "Envelope 1");
  EXPECT_EQ(plugin->getBus(false, 8)->getName(), "LFO 4");
  // On as it loads, which is when Studio looks.
  for (int bus = 1; bus < 9; ++bus) {
    EXPECT_TRUE(plugin->getBus(false, bus)->isEnabled());
    EXPECT_EQ(plugin->getBus(false, bus)->getNumberOfChannels(), 1);
  }
  EXPECT_EQ(plugin->getTotalNumOutputChannels(), 10);
}

TEST_F(Vst3Test, ItsControllersReachTheHostAndTheNotesStop) {
  EXPECT_TRUE(plugin->acceptsMidi());
  ASSERT_TRUE(plugin->producesMidi());
  Set("Envelope 1 CC", 74.0f / 119.0f);
  Set("Envelope 1 Sustain", 1.0f);
  juce::AudioBuffer<float> audio(plugin->getTotalNumOutputChannels(), kBlock);
  std::vector<int> values;
  for (int block = 0; block < 10; ++block) {
    audio.clear();
    juce::MidiBuffer midi;
    if (block == 1) midi.addEvent(juce::MidiMessage::noteOn(1, 60, juce::uint8{100}), 0);
    plugin->processBlock(audio, midi);
    for (const auto event : midi) {
      const auto message = event.getMessage();
      ASSERT_TRUE(message.isControllerOfType(74)) << message.getDescription();
      EXPECT_EQ(message.getChannel(), 1);
      values.push_back(message.getControllerValue());
    }
  }
  ASSERT_GT(values.size(), 10u);
  EXPECT_EQ(values.front(), 0);
  EXPECT_EQ(values.back(), 127);
  EXPECT_TRUE(std::ranges::is_sorted(values));
}

}  // namespace
}  // namespace multienvelope
