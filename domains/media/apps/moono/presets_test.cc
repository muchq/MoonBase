#include "domains/media/apps/moono/presets.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include "domains/media/apps/moono/parameters.h"

namespace moono {
namespace {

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
          presets(state, folder) {}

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

  juce::File File(const juce::String& name) const {
    return folder.getChildFile(name + Presets::kExtension);
  }
  std::vector<juce::String> Mine() {
    std::vector<juce::String> names;
    for (const auto& preset : presets().All())
      if (!preset.factory) names.push_back(preset.name);
    return names;
  }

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

TEST_F(PresetsTest, SavedSoundsComeBackInAFreshInstance) {
  float value = 0.02f;
  for (auto* parameter : plugin->processor->getParameters())
    parameter->setValueNotifyingHost(value += 0.03f);
  const auto values = plugin->Values();
  ASSERT_EQ(presets().SaveAs("Mine"), Saved::kYes);

  const auto other = Open();
  EXPECT_TRUE(other->presets.Load({"Mine"}));
  ExpectSame(other->Values(), values);
  EXPECT_EQ(other->presets.current(), Preset{"Mine"});
}

TEST_F(PresetsTest, ItKnowsWhatIsLoadedAndWhetherItChanged) {
  EXPECT_EQ(presets().current(), (Preset{"Init", true}));
  EXPECT_FALSE(presets().Changed());
  const float before = cutoff().getValue();
  cutoff().setValueNotifyingHost(0.9f);
  EXPECT_TRUE(presets().Changed());
  cutoff().setValueNotifyingHost(before + 0.002f);  // The least a drag can do.
  EXPECT_TRUE(presets().Changed());
  cutoff().setValueNotifyingHost(before + 1e-6f);  // A host's rounding.
  EXPECT_FALSE(presets().Changed());
  cutoff().setValueNotifyingHost(before);
  EXPECT_FALSE(presets().Changed());
  cutoff().setValueNotifyingHost(0.9f);
  ASSERT_EQ(presets().SaveAs("Bright"), Saved::kYes);
  EXPECT_EQ(presets().current(), Preset{"Bright"});
  EXPECT_FALSE(presets().Changed());
}

TEST_F(PresetsTest, AProjectRemembersItsPreset) {
  ASSERT_EQ(presets().SaveAs("Mine"), Saved::kYes);
  const auto reopen = [&] {
    const auto other = Open();
    EXPECT_TRUE(other->presets.Restore(*presets().Session()));
    ExpectSame(other->Values(), plugin->Values());
    EXPECT_EQ(other->presets.current(), presets().current());
    return other->presets.Changed();
  };
  EXPECT_FALSE(reopen());
  cutoff().setValueNotifyingHost(0.9f);
  EXPECT_TRUE(reopen());
  // Even when the preset itself is gone.
  File("Mine").deleteFile();
  EXPECT_TRUE(reopen());
  ASSERT_TRUE(presets().Load({"Init", true}));
  EXPECT_FALSE(reopen());
}

TEST_F(PresetsTest, AProjectFromBeforePresetsHasNone) {
  EXPECT_TRUE(presets().Restore(*plugin->state.copyState().createXml()));
  EXPECT_EQ(presets().current(), Preset{});
}

// Saving, renaming and deleting all go by the name.
TEST_F(PresetsTest, AProjectCannotNameAFileOutsideTheFolder) {
  for (const auto& name : {juce::String("../outside"), juce::String("Deleted/old"),
                           home.getChildFile("outside").getFullPathName()}) {
    auto session = *presets().Session();
    session.setAttribute("preset", name);
    session.setAttribute("preset_factory", 0);
    EXPECT_TRUE(presets().Restore(session));
    EXPECT_EQ(presets().current(), Preset{}) << name;
  }
}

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
TEST_F(PresetsTest, WhatThatFirstVersionSavedStillOpens) {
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
      wanted->getParameters()[i]->setValueNotifyingHost(value += 0.03f);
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

TEST_F(PresetsTest, ANewInstanceOpensWithTheDefault) {
  cutoff().setValueNotifyingHost(0.9f);
  ASSERT_EQ(presets().SaveAs(Presets::kDefault), Saved::kYes);
  const auto other = Open();
  EXPECT_NEAR(other->Parameter(id::kCutoff).getValue(), 0.9f, 1e-4f);
  EXPECT_EQ(other->presets.current(), Preset{"Default"});

  // A project's own settings win.
  cutoff().setValueNotifyingHost(0.2f);
  EXPECT_TRUE(other->presets.Restore(*presets().Session()));
  EXPECT_NEAR(other->Parameter(id::kCutoff).getValue(), 0.2f, 1e-4f);

  File("Default").replaceWithText("broken");
  EXPECT_EQ(Open()->presets.current(), (Preset{"Init", true}));
}

TEST_F(PresetsTest, ThePluginOpensWithTheDefault) {
  EXPECT_TRUE(Presets::DefaultFolder().isAChildOf(home));
  Presets players(plugin->state, Presets::DefaultFolder());
  cutoff().setValueNotifyingHost(0.9f);
  ASSERT_EQ(players.SaveAs(Presets::kDefault), Saved::kYes);
  const std::unique_ptr<juce::AudioProcessor> real(createPluginFilter());
  for (auto* parameter : real->getParameters())
    if (parameter->getName(32) == "Cutoff") {
      EXPECT_NEAR(parameter->getValue(), 0.9f, 1e-4f);
    }
}

TEST_F(PresetsTest, AnOlderPresetLoadsNewSettingsAtTheirDefaults) {
  ASSERT_EQ(presets().SaveAs("Old"), Saved::kYes);
  const auto xml = juce::parseXML(File("Old"));
  ASSERT_NE(xml, nullptr);
  xml->removeChildElement(xml->getChildByAttribute("id", id::kSubLevel), true);
  ASSERT_TRUE(xml->writeTo(File("Old")));
  plugin->Parameter(id::kSubLevel).setValueNotifyingHost(1.0f);
  EXPECT_TRUE(presets().Load({"Old"}));
  EXPECT_EQ(plugin->Parameter(id::kSubLevel).getValue(), 0.0f);
}

TEST_F(PresetsTest, AFileItCannotReadChangesNothing) {
  folder.createDirectory();
  File("Broken").replaceWithText("<Moono><PARAM");
  File("Foreign").replaceWithText("<SomeOtherPlugin/>");
  File("Empty").create();
  ASSERT_EQ(presets().SaveAs("Mine"), Saved::kYes);
  cutoff().setValueNotifyingHost(0.9f);
  for (const char* name : {"Broken", "Foreign", "Empty", "Missing"}) {
    EXPECT_FALSE(presets().Load({name})) << name;
    EXPECT_NEAR(cutoff().getValue(), 0.9f, 1e-4f) << name;
    EXPECT_EQ(presets().current(), Preset{"Mine"}) << name;
  }
}

TEST_F(PresetsTest, SteppingGoesRoundPastWhatItCannotRead) {
  folder.createDirectory();
  File("a broken").replaceWithText("broken");
  ASSERT_EQ(presets().SaveAs("b"), Saved::kYes);
  const auto all = presets().All();
  ASSERT_TRUE(presets().Load(all.front()));
  EXPECT_TRUE(presets().Step(-1));
  EXPECT_EQ(presets().current(), Preset{"b"});
  EXPECT_TRUE(presets().Step(1));
  EXPECT_EQ(presets().current(), all.front());
  for (size_t i = 0; i + 2 < all.size(); ++i) EXPECT_TRUE(presets().Step(1));
  EXPECT_EQ(presets().current(), Preset{"b"});
}

TEST_F(PresetsTest, AFactoryNameCanBeUsedAgain) {
  cutoff().setValueNotifyingHost(0.9f);
  ASSERT_EQ(presets().SaveAs("Init"), Saved::kYes);
  EXPECT_EQ(presets().current(), Preset{"Init"});
  ASSERT_TRUE(presets().Load({"Init", true}));
  EXPECT_EQ(cutoff().getValue(), cutoff().getDefaultValue());
  ASSERT_TRUE(presets().Load({"Init"}));
  EXPECT_NEAR(cutoff().getValue(), 0.9f, 1e-4f);
}

TEST_F(PresetsTest, NamesBecomeSafeFileNames) {
  EXPECT_EQ(presets().SaveAs("  ../AC/DC: 1.5  "), Saved::kYes);
  EXPECT_EQ(presets().current().name, "ACDC 1.5");
  EXPECT_EQ(Mine(), std::vector<juce::String>{"ACDC 1.5"});
  EXPECT_EQ(presets().SaveAs(juce::String::repeatedString("long ", 100)), Saved::kYes);
  EXPECT_TRUE(File(presets().current().name).existsAsFile());
  for (const char* name : {"", "  ", "///", "..", "."})
    EXPECT_EQ(presets().SaveAs(name), Saved::kNoName) << name;
  EXPECT_EQ(Mine().size(), 2u);
}

TEST_F(PresetsTest, SavingOverAnotherHasToBeMeant) {
  cutoff().setValueNotifyingHost(0.1f);
  ASSERT_EQ(presets().SaveAs("Mine"), Saved::kYes);
  cutoff().setValueNotifyingHost(0.9f);
  EXPECT_EQ(presets().SaveAs("Mine"), Saved::kExists);
  EXPECT_TRUE(presets().Changed());
  ASSERT_TRUE(presets().Load({"Mine"}));
  EXPECT_NEAR(cutoff().getValue(), 0.1f, 1e-4f);
  cutoff().setValueNotifyingHost(0.9f);
  EXPECT_EQ(presets().SaveAs("Mine", true), Saved::kYes);
  ASSERT_TRUE(presets().Load({"Mine"}));
  EXPECT_NEAR(cutoff().getValue(), 0.9f, 1e-4f);
}

TEST_F(PresetsTest, RenamingKeepsTheSoundAndNeverReplaces) {
  EXPECT_EQ(presets().Rename("Better"), Saved::kFailed);  // Built in.
  ASSERT_EQ(presets().SaveAs("One"), Saved::kYes);
  ASSERT_EQ(presets().SaveAs("Two"), Saved::kYes);
  cutoff().setValueNotifyingHost(0.9f);
  EXPECT_EQ(presets().Rename("One"), Saved::kExists);
  EXPECT_EQ(presets().Rename(" "), Saved::kNoName);
  EXPECT_EQ(presets().Rename("Two"), Saved::kYes);
  EXPECT_EQ(presets().Rename("Three"), Saved::kYes);
  EXPECT_EQ(presets().current(), Preset{"Three"});
  EXPECT_TRUE(presets().Changed());
  EXPECT_EQ(Mine(), (std::vector<juce::String>{"One", "Three"}));
}

TEST_F(PresetsTest, ADeletedPresetCanBeFoundAgain) {
  EXPECT_FALSE(presets().Delete());  // Built in.
  for (int i = 0; i < 2; ++i) {
    ASSERT_EQ(presets().SaveAs("Mine"), Saved::kYes);
    EXPECT_TRUE(presets().Delete());
    EXPECT_TRUE(Mine().empty());
    EXPECT_EQ(presets().current(), Preset{});  // The sound stays.
  }
  EXPECT_EQ(folder.getNumberOfChildFiles(juce::File::findFiles, "*"), 0);
  EXPECT_EQ(folder.getChildFile("Deleted").getNumberOfChildFiles(juce::File::findFiles, "*"), 2);
}

TEST_F(PresetsTest, AFolderItCannotWriteToSaysSo) {
  ASSERT_TRUE(folder.create());  // A file is in the way.
  EXPECT_EQ(presets().SaveAs("Mine"), Saved::kFailed);
  EXPECT_EQ(presets().current(), (Preset{"Init", true}));
}

TEST_F(PresetsTest, TheHostHearsThatTheProjectChanged) {
  struct : juce::AudioProcessorListener {
    void audioProcessorParameterChanged(juce::AudioProcessor*, int, float) override {}
    void audioProcessorChanged(juce::AudioProcessor*, const ChangeDetails& details) override {
      count += details.nonParameterStateChanged;
    }
    int count = 0;
  } host;
  plugin->processor->addListener(&host);
  presets().Load({"Init", true});
  EXPECT_EQ(host.count, 1);
  presets().SaveAs("Mine");
  EXPECT_EQ(host.count, 2);
  presets().Rename("Yours");
  EXPECT_EQ(host.count, 3);
  presets().Delete();
  EXPECT_EQ(host.count, 4);
  // Opening a project is not a change to it.
  presets().Restore(*presets().Session());
  EXPECT_EQ(host.count, 4);
  plugin->processor->removeListener(&host);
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
