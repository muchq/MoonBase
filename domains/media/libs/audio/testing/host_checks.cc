#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include "domains/media/libs/audio/testing/allocations.h"

// What a DAW does with the finished .vst3, through the code ours will use.
namespace audio::testing {
namespace {

constexpr int kRate = 48000, kBlock = 512;

class HostTest : public ::testing::Test {
 protected:
  void SetUp() override {
    const auto bundle =
        juce::File::getCurrentWorkingDirectory().getChildFile(std::getenv("BUNDLE"));
    format.findAllTypesForFile(found, bundle.getFullPathName());
    ASSERT_EQ(found.size(), 1);
    plugin = Load();
    ASSERT_NE(plugin, nullptr);
  }

  std::unique_ptr<juce::AudioPluginInstance> Load() {
    juce::String error;
    auto loaded = format.createInstanceFromDescription(*found[0], kRate, kBlock, error);
    EXPECT_NE(loaded, nullptr) << error;
    if (loaded != nullptr) loaded->prepareToPlay(kRate, kBlock);
    return loaded;
  }

  // The ones a DAW offers. JUCE adds 2080 more to a synth, for MIDI controllers.
  static std::vector<juce::AudioProcessorParameter*> Controls(juce::AudioPluginInstance& from) {
    std::vector<juce::AudioProcessorParameter*> controls;
    for (auto* parameter : from.getParameters())
      if (parameter->isAutomatable() && parameter != from.getBypassParameter())
        controls.push_back(parameter);
    return controls;
  }

  // A synth gets a note and an effect gets a tone, both from this sample on.
  void Fill(int start) {
    audio.setSize(
        juce::jmax(plugin->getTotalNumInputChannels(), plugin->getTotalNumOutputChannels()),
        kBlock);
    audio.clear();
    midi.clear();
    if (synth) midi.addEvent(juce::MidiMessage::noteOn(1, 60, juce::uint8{127}), start);
    for (int c = 0; !synth && c < audio.getNumChannels(); ++c)
      for (int i = start; i < kBlock; ++i)
        audio.setSample(c, i, 0.25f * std::sin(0.1f * static_cast<float>(i - start + 1)));
  }

  const bool synth = std::string(std::getenv("IS_SYNTH")) == "1";
  const juce::ScopedJuceInitialiser_GUI juce_;
  juce::VST3PluginFormatHeadless format;
  juce::OwnedArray<juce::PluginDescription> found;
  std::unique_ptr<juce::AudioPluginInstance> plugin;
  juce::AudioBuffer<float> audio;
  juce::MidiBuffer midi;
};

TEST_F(HostTest, IsListedByItsNameAndKind) {
  EXPECT_EQ(found[0]->name, std::getenv("PRODUCT"));
  EXPECT_EQ(found[0]->manufacturerName, "MuchQ");
  EXPECT_EQ(found[0]->isInstrument, synth);
}

TEST_F(HostTest, PlaysFromTheSampleItIsTold) {
  Fill(300);
  plugin->processBlock(audio, midi);
  EXPECT_EQ(audio.getMagnitude(0, 0, 300), 0.0f);
  // An effect may be late, by what it tells the host.
  for (int late = plugin->getLatencySamples(); late > 0; late -= kBlock) {
    audio.clear();
    midi.clear();
    plugin->processBlock(audio, midi);
  }
  EXPECT_GT(audio.getMagnitude(0, 0, kBlock), 0.01f);
}

TEST_F(HostTest, ASavedSoundOpensInANewInstance) {
  const auto controls = Controls(*plugin);
  ASSERT_FALSE(controls.empty());
  juce::Random random(1);
  for (auto* control : controls) control->setValue(random.nextFloat());
  Fill(0);
  plugin->processBlock(audio, midi);
  juce::MemoryBlock saved;
  plugin->getStateInformation(saved);

  const auto reopened = Load();
  ASSERT_NE(reopened, nullptr);
  juce::MemoryBlock fresh;
  reopened->getStateInformation(fresh);
  EXPECT_NE(saved, fresh);  // Or the rest shows nothing.
  reopened->setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
  juce::MemoryBlock again;
  reopened->getStateInformation(again);
  EXPECT_EQ(saved, again);
}

// Of the host's side: its lists of notes and parameter changes.
TEST_F(HostTest, HostingNeverAllocatesWhilePlaying) {
  Fill(0);
  plugin->processBlock(audio, midi);
  for (float setting : {0.25f, 0.75f}) {
    for (auto* control : Controls(*plugin)) control->setValue(setting);
    Fill(100);
    EXPECT_EQ(AllocationsIn([&] { plugin->processBlock(audio, midi); }), 0);
  }
}

}  // namespace
}  // namespace audio::testing
