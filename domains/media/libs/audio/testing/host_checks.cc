#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include "domains/media/libs/audio/testing/allocations.h"
#include "domains/media/libs/engine/loader.h"

// Every call in the process, from the host and the plug-in both.
extern "C" {
void* __libc_malloc(size_t size);
void* __libc_calloc(size_t count, size_t size);
void* __libc_realloc(void* old, size_t size);
void* __real_malloc(size_t size) { return __libc_malloc(size); }
void* __real_calloc(size_t count, size_t size) { return __libc_calloc(count, size); }
void* __real_realloc(void* old, size_t size) { return __libc_realloc(old, size); }
void* malloc(size_t size) noexcept { return __wrap_malloc(size); }
void* calloc(size_t count, size_t size) noexcept { return __wrap_calloc(count, size); }
void* realloc(void* old, size_t size) noexcept { return __wrap_realloc(old, size); }
}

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
    auto loaded = engine::Load(format, *found[0], kRate, kBlock, error);
    EXPECT_NE(loaded, nullptr) << error;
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
  // The channel that says whether it is playing.
  const int heard = std::atoi(std::getenv("HEARD"));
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
  // An effect may be late, by what it tells the host.
  const int late = plugin->getLatencySamples();
  int first = 0;
  for (int block = 0; block * kBlock <= 300 + late; ++block) {
    if (block > 0) {
      audio.clear();
      midi.clear();
      plugin->processBlock(audio, midi);
    }
    for (int i = 0; i < kBlock && audio.getSample(heard, i) == 0.0f; ++i) ++first;
    if (first < (block + 1) * kBlock) break;
  }
  EXPECT_GE(first, 300);
  EXPECT_LE(first, 300 + late + 16);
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
  // As they read, since a logarithm and its power are a rounding apart.
  const auto restored = Controls(*reopened);
  ASSERT_EQ(restored.size(), controls.size());
  for (size_t i = 0; i < controls.size(); ++i)
    EXPECT_EQ(restored[i]->getCurrentValueAsText(), controls[i]->getCurrentValueAsText())
        << controls[i]->getName(64);
}

// Getting it ready mustn't leave it ramping from its default sound to the saved one.
TEST_F(HostTest, ASavedSoundPlaysRightFromItsFirstSample) {
  juce::Random random(1);
  for (auto* control : Controls(*plugin)) control->setValue(random.nextFloat());
  Fill(0);
  plugin->processBlock(audio, midi);
  juce::MemoryBlock saved;
  plugin->getStateInformation(saved);

  const auto play = [&](juce::AudioPluginInstance& from) {
    from.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    std::vector<float> played;
    for (int block = 0; block < 4; ++block) {
      Fill(0);
      if (block > 0) midi.clear();
      from.processBlock(audio, midi);
      played.insert(played.end(), audio.getReadPointer(heard),
                    audio.getReadPointer(heard) + kBlock);
    }
    return played;
  };
  juce::String error;
  const auto untouched = format.createInstanceFromDescription(*found[0], kRate, kBlock, error);
  ASSERT_NE(untouched, nullptr) << error;
  untouched->prepareToPlay(kRate, kBlock);
  const auto loaded = Load();
  ASSERT_NE(loaded, nullptr);
  const auto expected = play(*untouched), actual = play(*loaded);
  EXPECT_NE(expected, std::vector<float>(expected.size()));  // Or the rest shows nothing.
  for (size_t i = 0; i < expected.size(); ++i)
    ASSERT_NEAR(actual[i], expected[i], 1e-6f) << "at sample " << i;
}

TEST_F(HostTest, TheCounterSeesInsideThePlugin) {
  EXPECT_GT(AllocationsIn([&] { plugin->prepareToPlay(2 * kRate, kBlock); }), 0);
}

TEST_F(HostTest, NothingAllocatesWhilePlayingFromTheFirstNote) {
  const auto chord = [&] {
    Fill(100);
    for (int note = 30; synth && note < 90; ++note)
      midi.addEvent(juce::MidiMessage::noteOn(1, note, juce::uint8{100}), 200);
  };
  chord();
  EXPECT_EQ(AllocationsIn([&] { plugin->processBlock(audio, midi); }), 0);
  for (float setting : {0.25f, 0.75f}) {
    for (auto* control : Controls(*plugin)) control->setValue(setting);
    chord();
    // What a plug-in sends lands in a list of the host's, which grows the first time it fills.
    if (plugin->producesMidi()) {
      plugin->processBlock(audio, midi);
      chord();
    }
    EXPECT_EQ(AllocationsIn([&] { plugin->processBlock(audio, midi); }), 0);
  }
}

}  // namespace
}  // namespace audio::testing
