#include "domains/media/libs/audio/presets/presets.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include "domains/media/apps/moono/chances.h"
#include "domains/media/apps/moono/factory_sounds.h"
#include "domains/media/apps/moono/parameters.h"

namespace moono {
namespace {

using audio::Preset;
using audio::Presets;
using Saved = Presets::Saved;

class PresetsTest : public ::testing::Test {
 protected:
  // A plug-in finds the player's folder under HOME.
  PresetsTest() {
    home.createDirectory();
    setenv("HOME", home.getFullPathName().toRawUTF8(), 1);
    plugin = Open();
  }
  ~PresetsTest() override { home.deleteRecursively(); }

  // One instance, with its state to hand.
  struct Instance {
    explicit Instance(const juce::File& folder)
        : processor(std::make_unique<juce::AudioProcessorGraph>()),
          state(*processor, nullptr, "Moono", CreateParameters()),
          presets(state, FactorySounds(), folder, NewSounds()) {}

    juce::RangedAudioParameter& Parameter(const char* id) { return *state.getParameter(id); }
    std::vector<float> Values() const {
      std::vector<float> values;
      for (auto* parameter : processor->getParameters()) values.push_back(parameter->getValue());
      return values;
    }
    void SetAll(float value) {
      for (auto* parameter : processor->getParameters()) parameter->setValueNotifyingHost(value);
    }

    std::unique_ptr<juce::AudioProcessor> processor;
    juce::AudioProcessorValueTreeState state;
    Presets presets;
  };

  std::unique_ptr<Instance> Open() { return std::make_unique<Instance>(folder); }
  Presets& presets() { return plugin->presets; }
  juce::RangedAudioParameter& cutoff() { return plugin->Parameter(id::kCutoff); }

  static void ExpectSame(const std::vector<float>& a, const std::vector<float>& b) {
    ASSERT_EQ(a.size(), b.size());
    for (size_t i = 0; i < a.size(); ++i) EXPECT_NEAR(a[i], b[i], 1e-4f) << i;
  }

  const juce::File home =
      juce::File(::testing::TempDir()).getNonexistentChildFile("presets", "", false);

  juce::ScopedJuceInitialiser_GUI juce_;
  const juce::File folder = home.getChildFile("mine");
  std::unique_ptr<Instance> plugin;
};

TEST_F(PresetsTest, ThePluginKeepsItsPresetInTheProject) {
  const std::unique_ptr<juce::AudioProcessor> real(createPluginFilter());
  juce::MemoryBlock saved;
  real->getStateInformation(saved);
  const auto xml =
      juce::AudioProcessor::getXmlFromBinary(saved.getData(), static_cast<int>(saved.getSize()));
  ASSERT_NE(xml, nullptr);
  ASSERT_TRUE(presets().SaveAs("Other") == Saved::kYes);
  EXPECT_TRUE(presets().Restore(*xml));
  EXPECT_EQ(presets().current(), (Preset{"Init", true}));
}

// Players keep their files and projects for years. These two were saved by the
// first version with presets: never save them again.
TEST_F(PresetsTest, WhatTheFirstVersionSavedStillOpens) {
  const auto testdata =
      juce::File::getCurrentWorkingDirectory().getChildFile("domains/media/apps/moono/testdata");
#if JUCE_MAC
  const auto players = home.getChildFile("Library/Audio/Presets/MuchQ/Moono");
#else
  const auto players = home.getChildFile(".config/MuchQ/Moono/Presets");
#endif
  ASSERT_TRUE(players.createDirectory());
  ASSERT_TRUE(
      testdata.getChildFile("Saved.moono").copyFileTo(players.getChildFile("Default.moono")));
  juce::MemoryBlock project;
  ASSERT_TRUE(testdata.getChildFile("project.state").loadFileAsData(project));

  const auto expect = [](const juce::AudioProcessor& real, float value) {
    const std::unique_ptr<juce::AudioProcessor> wanted(createPluginFilter());
    for (int i = 0; i < real.getParameters().size(); ++i) {
      if (real.getParameters()[i]->getVersionHint() > 3) {  // Newer than the files.
        EXPECT_EQ(real.getParameters()[i]->getValue(), real.getParameters()[i]->getDefaultValue());
        continue;
      }
      value += 0.03f;
      auto& same = *wanted->getParameters()[i];
      auto* const choice = dynamic_cast<juce::AudioParameterChoice*>(&same);
      if (choice != nullptr && choice->getParameterID() == id::kShape) {
        *choice = juce::roundToInt(value * 4.0f);  // There were five.
      } else {
        same.setValueNotifyingHost(value);
      }
      EXPECT_NEAR(real.getParameters()[i]->getValue(), wanted->getParameters()[i]->getValue(),
                  1e-4f)
          << real.getParameters()[i]->getName(64);
    }
  };
  const std::unique_ptr<juce::AudioProcessor> real(createPluginFilter());
  expect(*real, 0.02f);
  real->setStateInformation(project.getData(), static_cast<int>(project.getSize()));
  expect(*real, 0.06f);

  juce::MemoryBlock again;
  real->getStateInformation(again);
  const auto xml =
      juce::AudioProcessor::getXmlFromBinary(again.getData(), static_cast<int>(again.getSize()));
  ASSERT_NE(xml, nullptr);
  EXPECT_EQ(xml->getStringAttribute("preset"), "Saved");
  EXPECT_FALSE(xml->getBoolAttribute("preset_factory"));
  EXPECT_TRUE(xml->getBoolAttribute("preset_changed"));
}

TEST_F(PresetsTest, ThePluginOpensWithTheDefault) {
  EXPECT_TRUE(Presets::DefaultFolder("Moono").isAChildOf(home));
  Presets players(plugin->state, FactorySounds(), Presets::DefaultFolder("Moono"));
  cutoff().setValueNotifyingHost(0.9f);
  ASSERT_EQ(players.SaveAs(Presets::kDefault), Saved::kYes);
  const std::unique_ptr<juce::AudioProcessor> real(createPluginFilter());
  for (auto* parameter : real->getParameters())
    if (parameter->getName(32) == "Cutoff") {
      EXPECT_NEAR(parameter->getValue(), 0.9f, 1e-4f);
    }
}

// The dice leave the level alone, so from a loud sound the LFO has no room to add to it.
TEST_F(PresetsTest, TheDiceNeverSwingTheLevelNearFull) {
  int swings = 0;
  for (const float level : {-12.0f, -3.0f, -1.0f, 0.0f}) {
    auto& knob = plugin->Parameter(id::kLevel);
    auto& depth = plugin->Parameter("lfo_level");
    for (std::uint32_t seed = 0; seed < 100; ++seed) {
      knob.setValueNotifyingHost(knob.convertTo0to1(level));
      presets().Randomize(1.0f, seed);
      const float swing = std::abs(depth.convertFrom0to1(depth.getValue()));
      swings += swing > 0.01f;
      EXPECT_LE(level + swing, std::max(level, -1.0f) + 0.01f) << level << " " << seed;
    }
  }
  EXPECT_GT(swings, 10);
}

TEST_F(PresetsTest, FactorySoundsAreAllDifferentAndSetEverything) {
  std::vector<std::vector<float>> sounds;
  int factory = 0;
  for (const auto& preset : presets().All()) {
    if (!preset.factory) continue;
    ++factory;
    plugin->SetAll(1.0f);
    ASSERT_TRUE(presets().Load(preset)) << preset.name;
    const auto after_high = plugin->Values();
    plugin->SetAll(0.0f);
    ASSERT_TRUE(presets().Load(preset)) << preset.name;
    ExpectSame(plugin->Values(), after_high);
    for (const auto& sound : sounds) EXPECT_NE(sound, after_high) << preset.name;
    sounds.push_back(after_high);
  }
  EXPECT_GE(factory, 12);
}

TEST_F(PresetsTest, FactorySoundsAreHeardAndDoNotClip) {
  const auto all = presets().All();
  ASSERT_FALSE(all.empty());
  for (const auto& preset : all) {
    ASSERT_TRUE(presets().Load(preset));
    const std::unique_ptr<juce::AudioProcessor> real(createPluginFilter());
    juce::MemoryBlock session;
    juce::AudioProcessor::copyXmlToBinary(*presets().Session(), session);
    real->setStateInformation(session.getData(), static_cast<int>(session.getSize()));
    real->prepareToPlay(48000, 4800);
    float peak = 0.0f;
    for (int note : {36, 48, 60, 72}) {
      float loudest = 0.0f;
      for (int block = 0; block < 10; ++block) {  // A second each.
        juce::AudioBuffer<float> audio(2, 4800);
        juce::MidiBuffer midi;
        if (block == 0) midi.addEvent(juce::MidiMessage::noteOn(1, note, juce::uint8{127}), 0);
        if (block == 7) midi.addEvent(juce::MidiMessage::noteOff(1, note), 0);
        real->processBlock(audio, midi);
        loudest = std::max(loudest, audio.getRMSLevel(0, 0, 4800));
        peak = std::max(peak, audio.getMagnitude(0, 4800));
      }
      EXPECT_GT(loudest, 0.05f) << preset.name << " at " << note;
    }
    EXPECT_LT(peak, 0.95f) << preset.name;
  }
}

}  // namespace
}  // namespace moono
