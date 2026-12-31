#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>
#include <memory>

#include "domains/media/libs/audio/plugin/plugin.h"
#include "domains/media/libs/audio/testing/plugin_test.h"

// What every plug-in has to do with its parameters.
namespace audio::testing {
namespace {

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

// Loading one clamps what is out of range, and skips what isn't a parameter, without a word.
TEST_F(PluginTest, BuiltInSoundsAskOnlyForWhatTheKnobsCanReach) {
  auto& ours = dynamic_cast<Plugin&>(*plugin);
  for (const auto& sound : ours.presets().factory()) {
    for (const auto& [id, value] : sound.settings) {
      SCOPED_TRACE(juce::String(sound.name) + ": " + id);
      const auto& range = Parameter(id).getNormalisableRange();
      EXPECT_GE(value, range.start);
      EXPECT_LE(value, range.end);
    }
  }
}

}  // namespace
}  // namespace audio::testing
