#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <cstddef>
#include <cstdlib>
#include <memory>
#include <vector>

#include "domains/media/libs/audio/testing/allocations.h"
#include "domains/media/libs/audio/testing/play_head.h"

namespace audio::testing {
namespace {

TEST(RealtimeTest, TheCounterCounts) {
  const std::vector<juce::uint8> dump(1000, 1);
  juce::MidiMessage copy;
  const auto message = juce::MidiMessage::createSysExMessage(dump.data(), 1000);
  EXPECT_GT(AllocationsIn([&] { copy = message; }), 0);
}

// An allocation can wait on a lock, and so drop the sound.
TEST(RealtimeTest, TheAudioCallbackNeverAllocates) {
  const juce::ScopedJuceInitialiser_GUI juce;
  const std::vector<juce::uint8> dump(1000, 1);
  juce::MidiBuffer notes;
  notes.addEvent(juce::MidiMessage::createSysExMessage(dump.data(), 1000), 0);
  notes.addEvent(juce::MidiMessage::noteOn(1, 60, juce::uint8{127}), 100);
  notes.addEvent(juce::MidiMessage::createSysExMessage(dump.data(), 1000), 200);
  notes.addEvent(juce::MidiMessage::pitchWheel(1, 0), 250);
  notes.addEvent(juce::MidiMessage::controllerEvent(1, 1, 90), 260);
  notes.addEvent(juce::MidiMessage::noteOff(1, 60), 300);
  // More than a synth has voices for.
  for (int note = 30; note < 90; ++note)
    notes.addEvent(juce::MidiMessage::noteOn(1, note, juce::uint8{100}), 310);
  // One that sends MIDI leaves it in place of what it was given.
  juce::MidiBuffer midi;
  const std::unique_ptr<juce::AudioProcessor> plugin(createPluginFilter());
  ASSERT_TRUE(plugin->enableAllBuses());
  juce::AudioBuffer<float> audio(
      juce::jmax(2, plugin->getTotalNumInputChannels(), plugin->getTotalNumOutputChannels()), 512);
  plugin->prepareToPlay(48000, 512);
  PlayHead host;
  host.Play(150.0, 3.0);
  plugin->setPlayHead(&host);
  // For an effect to work on. A synth ignores it.
  const auto fill = [&] {
    juce::Random random(1);
    for (int c = 0; c < audio.getNumChannels(); ++c)
      for (int i = 0; i < 512; ++i) audio.setSample(c, i, 4.0f * random.nextFloat() - 2.0f);
  };
  const auto play = [&] {
    fill();
    midi = notes;
    EXPECT_EQ(AllocationsIn([&] { plugin->processBlock(audio, midi); }), 0);
    fill();
    midi = notes;
    EXPECT_EQ(AllocationsIn([&] { plugin->processBlockBypassed(audio, midi); }), 0);
  };
  play();
  if (plugin->acceptsMidi()) {
    // The notes between the dumps still land where they should.
    plugin->reset();
    midi = notes;
    plugin->processBlock(audio, midi);
    // A synth is all that it plays. One that moves others has a signal to go by.
    const int heard = std::atoi(std::getenv("HEARD"));
    const auto loudest = [&](int from, int samples) {
      return heard == 0 ? audio.getMagnitude(from, samples)
                        : audio.getMagnitude(heard, from, samples);
    };
    EXPECT_EQ(loudest(0, 100), 0.0f);
    EXPECT_GT(loudest(100, 200), 0.01f);
  }

  for (float setting : {0.0f, 0.5f, 1.0f}) {
    for (auto* parameter : plugin->getParameters()) parameter->setValueNotifyingHost(setting);
    play();
  }
}

// Several instances are often open at once.
TEST(MemoryTest, EditorsShareTheirPictures) {
  const juce::ScopedJuceInitialiser_GUI juce;
  const std::unique_ptr<juce::AudioProcessor> plugins[] = {
      std::unique_ptr<juce::AudioProcessor>(createPluginFilter()),
      std::unique_ptr<juce::AudioProcessor>(createPluginFilter())};
  std::unique_ptr<juce::AudioProcessorEditor> editors[2];
  const auto open = [&](size_t i) { editors[i].reset(plugins[i]->createEditorAndMakeActive()); };
  AllocationsIn([&] { open(0); });
  EXPECT_GT(bytes, 4u << 20);  // It draws the backdrop.
  AllocationsIn([&] { open(1); });
  EXPECT_LT(bytes, 1u << 20);
  for (size_t i : {0, 1}) plugins[i]->editorBeingDeleted(editors[i].get());
}

}  // namespace
}  // namespace audio::testing
