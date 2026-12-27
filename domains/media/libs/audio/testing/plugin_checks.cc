#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>
#include <memory>
#include <set>

#include "domains/media/libs/audio/testing/plugin_test.h"

// What every synth has to do, whatever it sounds like.
namespace audio::testing {
namespace {

TEST_F(PluginTest, NotesStartOnTheirSample) {
  const auto audio = Render(512, At(300, Note()));
  EXPECT_EQ(audio.getMagnitude(0, 300), 0.0f);
  EXPECT_GT(audio.getMagnitude(300, 212), 0.01f);
}

TEST_F(PluginTest, BlockSizeDoesNotChangeTheSound) {
  const auto whole = Render(512, At(100, Note()));
  plugin->reset();
  Render(100);
  const auto first = Render(1, At(0, Note()));
  const auto rest = Render(411);
  EXPECT_EQ(whole.getSample(0, 100), first.getSample(0, 0));
  for (int i = 0; i < 411; ++i) ASSERT_EQ(whole.getSample(0, 101 + i), rest.getSample(0, i)) << i;
}

TEST_F(PluginTest, MonoAndStereoCarryTheSameSignal) {
  const auto stereo = Render(512, At(0, Note()));
  for (int i = 0; i < 512; ++i) ASSERT_EQ(stereo.getSample(0, i), stereo.getSample(1, i));

  juce::AudioProcessor::BusesLayout mono;
  mono.outputBuses.add(juce::AudioChannelSet::mono());
  ASSERT_TRUE(plugin->setBusesLayout(mono));
  plugin->prepareToPlay(kRate, 512);
  EXPECT_GT(Render(512, At(0, Note())).getMagnitude(0, 512), 0.01f);

  juce::AudioProcessor::BusesLayout surround;
  surround.outputBuses.add(juce::AudioChannelSet::create5point1());
  EXPECT_FALSE(plugin->checkBusesLayoutSupported(surround));
}

TEST_F(PluginTest, NoteOffAndAllNotesOffRelease) {
  for (const auto& off : {juce::MidiMessage::noteOff(1, 60), juce::MidiMessage::allNotesOff(1),
                          juce::MidiMessage::noteOn(1, 60, juce::uint8{0})}) {
    Render(512, At(0, Note()));
    EXPECT_GT(Render(512, At(0, off)).getMagnitude(0, 512), 0.01f);
    Render(kRate);
    EXPECT_EQ(Render(512).getMagnitude(0, 512), 0.0f);
  }
}

TEST_F(PluginTest, AllSoundOffAndResetSilence) {
  Render(512, At(0, Note()));
  EXPECT_EQ(Render(512, At(0, juce::MidiMessage::allSoundOff(1))).getMagnitude(0, 512), 0.0f);
  Render(512, At(0, Note()));
  EXPECT_GT(Render(512).getMagnitude(0, 512), 0.01f);
  plugin->reset();
  EXPECT_EQ(Render(512).getMagnitude(0, 512), 0.0f);
}

// JUCE's wrappers add the bypass and call this in place of processBlock.
TEST_F(PluginTest, ANoteReleasedWhileBypassedDoesNotHang) {
  const auto bypassed = [&](juce::MidiBuffer midi) {
    juce::AudioBuffer<float> audio(2, kRate);
    plugin->processBlockBypassed(audio, midi);
    return audio.getMagnitude(0, kRate);
  };
  Render(512, At(0, Note()));
  EXPECT_EQ(bypassed({}), 0.0f);
  EXPECT_GT(Render(512).getMagnitude(0, 512), 0.01f);  // Still held, so still there.
  EXPECT_EQ(bypassed(At(0, juce::MidiMessage::noteOff(1, 60))), 0.0f);
  EXPECT_EQ(Render(512).getMagnitude(0, 512), 0.0f);
}

TEST_F(PluginTest, StateComesBackInAFreshInstance) {
  // Each at a place of its own, so that two swapped would show.
  const auto& parameters = plugin->getParameters();
  for (int i = 0; i < parameters.size(); ++i)
    parameters[i]->setValueNotifyingHost(static_cast<float>(i + 1) /
                                         static_cast<float>(parameters.size() + 1));
  juce::MemoryBlock saved;
  plugin->getStateInformation(saved);

  const std::unique_ptr<juce::AudioProcessor> other(createPluginFilter());
  other->setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
  for (int i = 0; i < plugin->getParameters().size(); ++i)
    EXPECT_NEAR(other->getParameters()[i]->getValue(), plugin->getParameters()[i]->getValue(),
                1e-4f)
        << i;
}

TEST_F(PluginTest, BrokenStateIsIgnored) {
  auto& first = *plugin->getParameters()[0];
  first.setValueNotifyingHost(1.0f);
  plugin->setStateInformation(nullptr, 0);
  plugin->setStateInformation("not a preset", 12);
  juce::MemoryBlock foreign;
  juce::AudioProcessor::copyXmlToBinary(juce::XmlElement("SomeOtherPlugin"), foreign);
  plugin->setStateInformation(foreign.getData(), static_cast<int>(foreign.getSize()));
  EXPECT_EQ(first.getValue(), 1.0f);
}

TEST_F(PluginTest, NonFiniteStateValuesAreIgnored) {
  juce::MemoryBlock saved;
  plugin->getStateInformation(saved);
  const auto xml =
      juce::AudioProcessor::getXmlFromBinary(saved.getData(), static_cast<int>(saved.getSize()));
  ASSERT_NE(xml, nullptr);
  int values = 0;
  for (auto* parameter : xml->getChildIterator()) {
    ASSERT_TRUE(parameter->hasAttribute("value"));
    parameter->setAttribute("value", ++values % 2 == 0 ? "nan" : "inf");
  }
  EXPECT_EQ(values, plugin->getParameters().size());
  juce::AudioProcessor::copyXmlToBinary(*xml, saved);
  plugin->setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
  for (auto* parameter : plugin->getParameters())
    EXPECT_TRUE(std::isfinite(parameter->getValue())) << parameter->getName(32);
}

TEST_F(PluginTest, WhatAValueReadsAsCanBeTypedBackIn) {
  for (auto* parameter : plugin->getParameters()) {
    for (float value : {0.0f, 0.2f, 0.5f, 0.8f, 1.0f}) {
      const auto text = parameter->getText(value, 0);
      EXPECT_EQ(parameter->getText(parameter->getValueForText(text), 0), text);
    }
  }
}

// Hosts ask from any thread, and may not have played anything since.
TEST_F(PluginTest, TheTailFollowsTheSettingsBeforeTheNextBlock) {
  Render(512);
  std::set<double> tails;
  for (float setting : {0.0f, 0.3f, 1.0f}) {
    for (auto* parameter : plugin->getParameters()) parameter->setValueNotifyingHost(setting);
    tails.insert(plugin->getTailLengthSeconds());
  }
  EXPECT_EQ(tails.size(), 3u);
}

TEST_F(PluginTest, AnySettingsStayFiniteAndBounded) {
  juce::Random random(1);
  for (int i = 0; i < 100; ++i) {
    for (auto* parameter : plugin->getParameters())
      parameter->setValueNotifyingHost(
          random.nextInt(3) == 0 ? static_cast<float>(random.nextInt(2)) : random.nextFloat());
    const auto audio = Render(4800, At(0, Note(random.nextInt(128))));
    for (int s = 0; s < audio.getNumSamples(); ++s) {
      ASSERT_TRUE(std::isfinite(audio.getSample(0, s))) << i;
      ASSERT_LE(std::abs(audio.getSample(0, s)), 1.0f) << i;  // Or it clips.
    }
  }
}

}  // namespace
}  // namespace audio::testing
