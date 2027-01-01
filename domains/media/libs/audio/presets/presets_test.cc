#include "domains/media/libs/audio/presets/presets.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <future>
#include <memory>
#include <thread>
#include <utility>
#include <vector>

namespace audio {
namespace {

using Saved = Presets::Saved;

// A made-up plug-in with two controls.
const std::vector<FactorySound> kFactory{
    {"Plain", {}}, {"Loud", {{"loud", 0.75f}}}, {"Both", {{"loud", 0.5f}, {"warm", 40.0f}}}};

juce::AudioProcessorValueTreeState::ParameterLayout Controls() {
  return {std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("loud", 1), "Loud",
                                                      juce::NormalisableRange<float>(0, 1), 0.25f),
          std::make_unique<juce::AudioParameterFloat>(
              juce::ParameterID("warm", 1), "Warm", juce::NormalisableRange<float>(0, 100), 0.0f)};
}

class PresetsTest : public ::testing::Test {
 protected:
  PresetsTest() { plugin = Open(); }
  ~PresetsTest() override { home.deleteRecursively(); }

  // One instance, with its state to hand.
  struct Instance {
    explicit Instance(const juce::File& folder)
        : processor(std::make_unique<juce::AudioProcessorGraph>()),
          state(*processor, nullptr, "Drum", Controls()),
          presets(state, kFactory, folder, {.spans = {{"loud", 0.5f, 1}, {"warm", 20, 60}}}) {}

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
  juce::RangedAudioParameter& loud() { return plugin->Parameter("loud"); }

  juce::File File(const juce::String& name) const { return folder.getChildFile(name + ".drum"); }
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
  EXPECT_EQ(presets().current(), (Preset{"Plain", true}));
  EXPECT_FALSE(presets().Changed());
  const float before = loud().getValue();
  loud().setValueNotifyingHost(0.9f);
  EXPECT_TRUE(presets().Changed());
  loud().setValueNotifyingHost(before + 0.002f);  // The least a drag can do.
  EXPECT_TRUE(presets().Changed());
  loud().setValueNotifyingHost(before + 1e-6f);  // A host's rounding.
  EXPECT_FALSE(presets().Changed());
  loud().setValueNotifyingHost(before);
  EXPECT_FALSE(presets().Changed());
  loud().setValueNotifyingHost(0.9f);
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
  loud().setValueNotifyingHost(0.9f);
  EXPECT_TRUE(reopen());
  // Even when the preset itself is gone.
  File("Mine").deleteFile();
  EXPECT_TRUE(reopen());
  ASSERT_TRUE(presets().Load({"Plain", true}));
  EXPECT_FALSE(reopen());
}

// Which row of the editor is open is no part of the sound.
TEST_F(PresetsTest, AProjectRemembersItsOpenRowAndAPresetDoesNot) {
  EXPECT_FALSE(presets().fx_open());
  presets().SetFxOpen(true);
  EXPECT_FALSE(presets().Changed());
  const auto other = Open();
  EXPECT_TRUE(other->presets.Restore(*presets().Session()));
  EXPECT_TRUE(other->presets.fx_open());
  EXPECT_FALSE(other->presets.Changed());
  ASSERT_EQ(presets().SaveAs("Mine"), Saved::kYes);
  presets().SetFxOpen(false);
  ASSERT_TRUE(presets().Load({"Plain", true}));
  EXPECT_FALSE(presets().fx_open());
  ASSERT_TRUE(presets().Load({"Mine"}));
  EXPECT_FALSE(presets().fx_open());
  ASSERT_TRUE(other->presets.Load({"Mine"}));
  EXPECT_TRUE(other->presets.fx_open());
}

TEST_F(PresetsTest, ARowClosedAfterReopeningStaysClosed) {
  presets().SetFxOpen(true);
  const auto reopened = Open();
  ASSERT_TRUE(reopened->presets.Restore(*presets().Session()));
  reopened->presets.SetFxOpen(false);
  const auto again = Open();
  ASSERT_TRUE(again->presets.Restore(*reopened->presets.Session()));
  EXPECT_FALSE(again->presets.fx_open());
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

TEST_F(PresetsTest, ANewInstanceOpensWithTheDefault) {
  loud().setValueNotifyingHost(0.9f);
  ASSERT_EQ(presets().SaveAs(Presets::kDefault), Saved::kYes);
  const auto other = Open();
  EXPECT_NEAR(other->Parameter("loud").getValue(), 0.9f, 1e-4f);
  EXPECT_EQ(other->presets.current(), Preset{"Default"});

  // A project's own settings win.
  loud().setValueNotifyingHost(0.2f);
  EXPECT_TRUE(other->presets.Restore(*presets().Session()));
  EXPECT_NEAR(other->Parameter("loud").getValue(), 0.2f, 1e-4f);

  File("Default").replaceWithText("broken");
  EXPECT_EQ(Open()->presets.current(), (Preset{"Plain", true}));
}

TEST_F(PresetsTest, FactorySoundsSetEverything) {
  for (float before : {0.0f, 1.0f}) {
    plugin->SetAll(before);
    ASSERT_TRUE(presets().Load({"Loud", true}));
    ExpectSame(plugin->Values(), {0.75f, 0.0f});
    plugin->SetAll(before);
    ASSERT_TRUE(presets().Load({"Both", true}));
    ExpectSame(plugin->Values(), {0.5f, 0.4f});
  }
  EXPECT_FALSE(presets().Load({"No such sound", true}));
  EXPECT_EQ(presets().current(), (Preset{"Both", true}));
}

TEST_F(PresetsTest, FactorySoundsOutliveTheListTheyCameIn) {
  auto list = std::make_unique<std::vector<FactorySound>>(kFactory);
  Presets other(plugin->state, *list, folder);
  list.reset();
  EXPECT_TRUE(other.Load({"Loud", true}));
}

// A host may restore or save a project on a thread of its own.
TEST_F(PresetsTest, AProjectOpenedDuringALoadKeepsNameAndSoundTogether) {
  ASSERT_TRUE(presets().Load({"Both", true}));
  const auto session = presets().Session();
  for (int i = 0; i < 2000; ++i) {
    std::thread host([&] { EXPECT_TRUE(presets().Restore(*session)); });
    EXPECT_TRUE(presets().Load({"Loud", true}));
    host.join();
    ASSERT_FALSE(presets().Changed());
    ASSERT_NEAR(loud().getValue(), presets().current().name == "Loud" ? 0.75f : 0.5f, 1e-4f) << i;
  }
}

TEST_F(PresetsTest, AProjectSavedDuringALoadKeepsNameAndSoundTogether) {
  ASSERT_TRUE(presets().Load({"Both", true}));
  std::atomic<bool> done{false};
  std::thread player([&] {
    for (int i = 0; !done; ++i) presets().Load({i % 2 == 0 ? "Loud" : "Both", true});
  });
  for (int i = 0; i < 2000 && !HasFailure(); ++i) {
    const auto session = presets().Session();
    const auto* const loud = session->getChildByAttribute("id", "loud");
    EXPECT_NEAR(loud->getDoubleAttribute("value"),
                session->getStringAttribute("preset") == "Loud" ? 0.75 : 0.5, 1e-4);
    EXPECT_EQ(session->getIntAttribute("preset_changed"), 0);
  }
  done = true;
  player.join();
}

TEST_F(PresetsTest, AProjectOpenedDuringASaveStaysOutOfThePlayersFile) {
  ASSERT_TRUE(presets().Load({"Both", true}));
  const auto session = presets().Session();
  ASSERT_TRUE(presets().Load({"Loud", true}));
  ASSERT_EQ(presets().SaveAs("Mine"), Saved::kYes);
  for (int i = 0; i < 1000; ++i) {
    std::thread host([&] { presets().Restore(*session); });
    presets().Save();
    host.join();
    ASSERT_TRUE(presets().Load({"Mine"}));
    ASSERT_NEAR(loud().getValue(), 0.75f, 1e-4f) << i;
  }
}

TEST_F(PresetsTest, AHostCanSaveTheProjectFromAnotherThreadWhenTold) {
  struct Host final : juce::AudioProcessorListener {
    explicit Host(Presets& p) : presets(p) {}
    void audioProcessorParameterChanged(juce::AudioProcessor*, int, float) override {}
    void audioProcessorChanged(juce::AudioProcessor*, const ChangeDetails&) override {
      auto saving = std::async(std::launch::async, [this] { presets.Session(); });
      // Not forever, so that a deadlock is a failure.
      saved += saving.wait_for(std::chrono::seconds(5)) == std::future_status::ready ? 1 : 0;
      waiting.push_back(std::move(saving));
    }
    Presets& presets;
    int saved = 0;
    std::vector<std::future<void>> waiting;
  } host(presets());
  plugin->processor->addListener(&host);
  presets().Load({"Loud", true});
  presets().SaveAs("Mine");
  presets().Save();
  presets().Rename("Yours");
  presets().Delete();
  plugin->processor->removeListener(&host);
  EXPECT_EQ(host.saved, 5);
}

TEST_F(PresetsTest, EachPluginHasItsOwnFolder) {
  EXPECT_NE(Presets::DefaultFolder("Drum"), Presets::DefaultFolder("Organ"));
}

// Its usual place for presets can belong to root, and then nothing can be saved there.
TEST_F(PresetsTest, OnAMacANewFolderIsOutOfOtherInstallersWay) {
  const auto library = folder.getChildFile("Library");
  ASSERT_TRUE(library.getChildFile("Audio/Presets/Someone Else").createDirectory());
  EXPECT_EQ(Presets::MacFolder(library, "Organ"),
            library.getChildFile("Application Support/MuchQ/Organ/Presets"));
}

TEST_F(PresetsTest, OnAMacTheFolderStaysTheSameWhenTheUsualOneAppears) {
  const auto library = folder.getChildFile("Library");
  const auto first = Presets::MacFolder(library, "Organ");
  ASSERT_TRUE(first.createDirectory());
  const auto usual = library.getChildFile("Audio/Presets/MuchQ/Organ");
  ASSERT_TRUE(usual.getChildFile("Mine.organ").create());
  EXPECT_EQ(Presets::MacFolder(library, "Organ"), first);
  EXPECT_EQ(first.getNumberOfChildFiles(juce::File::findFiles), 0);
}

TEST_F(PresetsTest, OnAMacPresetsFromBeforeAreCopiedOnce) {
  const auto library = folder.getChildFile("Library");
  const auto usual = library.getChildFile("Audio/Presets/MuchQ/Organ");
  for (const char* name : {"Mine.organ", "Deleted/Gone.organ"}) {
    ASSERT_TRUE(usual.getChildFile(name).create());
    ASSERT_TRUE(usual.getChildFile(name).replaceWithText(name));
  }
  const auto ours = Presets::MacFolder(library, "Organ");
  ASSERT_NE(ours, usual);
  for (const char* name : {"Mine.organ", "Deleted/Gone.organ"}) {
    EXPECT_EQ(ours.getChildFile(name).loadFileAsString(), name);
    EXPECT_EQ(usual.getChildFile(name).loadFileAsString(), name);
  }
  EXPECT_EQ(ours.getParentDirectory().getNumberOfChildFiles(juce::File::findFilesAndDirectories),
            1);

  ASSERT_TRUE(ours.getChildFile("Mine.organ").deleteFile());
  Presets::MacFolder(library, "Organ");
  EXPECT_FALSE(ours.getChildFile("Mine.organ").exists());
}

TEST_F(PresetsTest, OnAMacACopyThatFailsPartwayIsTriedAgain) {
  const auto library = folder.getChildFile("Library");
  const auto usual = library.getChildFile("Audio/Presets/MuchQ/Organ");
  ASSERT_TRUE(usual.getChildFile("Mine.organ").create());
  const auto broken = usual.getChildFile("Broken.organ");
  ASSERT_TRUE(folder.getChildFile("nothing").createSymbolicLink(broken, false));
  const auto ours = Presets::MacFolder(library, "Organ");
  EXPECT_FALSE(ours.exists());
  EXPECT_EQ(ours.getParentDirectory().getNumberOfChildFiles(juce::File::findFilesAndDirectories),
            0);
  ASSERT_TRUE(broken.deleteFile());
  Presets::MacFolder(library, "Organ");
  EXPECT_TRUE(ours.getChildFile("Mine.organ").exists());
}

TEST_F(PresetsTest, ItKnowsHowMuchOfItsFolderExists) {
  ASSERT_TRUE(home.createDirectory());
  EXPECT_EQ(presets().NearestFolder(), home);
  ASSERT_EQ(presets().SaveAs("Mine"), Saved::kYes);
  EXPECT_EQ(presets().NearestFolder(), folder);
}

TEST_F(PresetsTest, AnOlderPresetLoadsNewSettingsAtTheirDefaults) {
  ASSERT_EQ(presets().SaveAs("Old"), Saved::kYes);
  const auto xml = juce::parseXML(File("Old"));
  ASSERT_NE(xml, nullptr);
  xml->removeChildElement(xml->getChildByAttribute("id", "warm"), true);
  ASSERT_TRUE(xml->writeTo(File("Old")));
  plugin->Parameter("warm").setValueNotifyingHost(1.0f);
  EXPECT_TRUE(presets().Load({"Old"}));
  EXPECT_EQ(plugin->Parameter("warm").getValue(), 0.0f);
}

TEST_F(PresetsTest, AFileItCannotReadChangesNothing) {
  folder.createDirectory();
  File("Broken").replaceWithText("<Drum><PARAM");
  File("Foreign").replaceWithText("<SomeOtherPlugin/>");
  File("Empty").create();
  ASSERT_EQ(presets().SaveAs("Mine"), Saved::kYes);
  loud().setValueNotifyingHost(0.9f);
  for (const char* name : {"Broken", "Foreign", "Empty", "Missing"}) {
    EXPECT_FALSE(presets().Load({name})) << name;
    EXPECT_NEAR(loud().getValue(), 0.9f, 1e-4f) << name;
    EXPECT_EQ(presets().current(), Preset{"Mine"}) << name;
  }
}

TEST_F(PresetsTest, AValueThatIsNotANumberLoadsTheDefault) {
  folder.createDirectory();
  for (const char* value : {"nan", "inf"}) {
    File("Odd").replaceWithText(juce::String("<Drum><PARAM id=\"loud\" value=\"") + value +
                                "\"/><PARAM id=\"warm\" value=\"40\"/></Drum>");
    plugin->SetAll(1.0f);
    EXPECT_TRUE(presets().Load({"Odd"}));
    ExpectSame(plugin->Values(), {0.25f, 0.4f});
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
  loud().setValueNotifyingHost(0.9f);
  ASSERT_EQ(presets().SaveAs("Plain"), Saved::kYes);
  EXPECT_EQ(presets().current(), Preset{"Plain"});
  ASSERT_TRUE(presets().Load({"Plain", true}));
  EXPECT_EQ(loud().getValue(), loud().getDefaultValue());
  ASSERT_TRUE(presets().Load({"Plain"}));
  EXPECT_NEAR(loud().getValue(), 0.9f, 1e-4f);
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
  loud().setValueNotifyingHost(0.1f);
  ASSERT_EQ(presets().SaveAs("Mine"), Saved::kYes);
  loud().setValueNotifyingHost(0.9f);
  EXPECT_EQ(presets().SaveAs("Mine"), Saved::kExists);
  EXPECT_TRUE(presets().Changed());
  ASSERT_TRUE(presets().Load({"Mine"}));
  EXPECT_NEAR(loud().getValue(), 0.1f, 1e-4f);
  loud().setValueNotifyingHost(0.9f);
  EXPECT_EQ(presets().SaveAs("Mine", true), Saved::kYes);
  ASSERT_TRUE(presets().Load({"Mine"}));
  EXPECT_NEAR(loud().getValue(), 0.9f, 1e-4f);
}

TEST_F(PresetsTest, RenamingKeepsTheSoundAndNeverReplaces) {
  EXPECT_EQ(presets().Rename("Better"), Saved::kFailed);  // Built in.
  ASSERT_EQ(presets().SaveAs("One"), Saved::kYes);
  ASSERT_EQ(presets().SaveAs("Two"), Saved::kYes);
  loud().setValueNotifyingHost(0.9f);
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
  EXPECT_EQ(presets().current(), (Preset{"Plain", true}));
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
  presets().Load({"Plain", true});
  EXPECT_EQ(host.count, 1);
  presets().SaveAs("Mine");
  EXPECT_EQ(host.count, 2);
  presets().Rename("Yours");
  EXPECT_EQ(host.count, 3);
  presets().Delete();
  EXPECT_EQ(host.count, 4);
  presets().SetFxOpen(true);
  EXPECT_EQ(host.count, 5);
  // Opening a project is not a change to it.
  presets().Restore(*presets().Session());
  EXPECT_EQ(host.count, 5);
  plugin->processor->removeListener(&host);
}

TEST_F(PresetsTest, UndoBringsBackTheSoundBeforeTheLastRandomize) {
  EXPECT_FALSE(presets().CanUndo());
  presets().Undo();  // Does nothing.
  EXPECT_FALSE(presets().Changed());

  presets().Randomize(1, 1);
  const auto first = plugin->Values();
  EXPECT_TRUE(presets().Changed());
  EXPECT_EQ(presets().current(), (Preset{"Plain", true}));
  presets().Randomize(1, 2);
  EXPECT_NE(plugin->Values(), first);
  loud().setValueNotifyingHost(0.1f);  // By hand, since.
  ASSERT_TRUE(presets().CanUndo());
  presets().Undo();
  ExpectSame(plugin->Values(), first);
  EXPECT_FALSE(presets().CanUndo());
}

TEST_F(PresetsTest, UndoneItIsThePresetAgain) {
  ASSERT_TRUE(presets().Load({"Both", true}));
  presets().Randomize(1, 1);
  presets().Undo();
  EXPECT_FALSE(presets().Changed());
}

TEST_F(PresetsTest, UndoEndsWithTheSoundItWasFor) {
  presets().Randomize(1, 1);
  ASSERT_EQ(presets().SaveAs("Mine"), Saved::kYes);
  EXPECT_TRUE(presets().CanUndo());  // Saving is not another sound.
  const auto session = presets().Session();
  ASSERT_TRUE(presets().Load({"Loud", true}));
  EXPECT_FALSE(presets().CanUndo());
  presets().Randomize(1, 1);
  ASSERT_TRUE(presets().Restore(*session));
  EXPECT_FALSE(presets().CanUndo());
}

// What a host needs to write automation, and it may save the project from inside.
TEST_F(PresetsTest, RandomizingIsOneGestureForEachParameterThatMoves) {
  struct Recorder final : juce::AudioProcessorParameter::Listener {
    explicit Recorder(Presets& owner) : presets(owner) {}
    void parameterValueChanged(int index, float) override { log << index; }
    void parameterGestureChanged(int, bool starting) override {
      log << (starting ? "(" : ")");
      std::thread([this] { presets.Session(); }).join();
    }
    Presets& presets;
    juce::String log;
  } recorder(presets());
  for (auto* parameter : plugin->processor->getParameters()) parameter->addListener(&recorder);
  presets().Randomize(1, 1);
  EXPECT_EQ(recorder.log, "(0)(1)");
  recorder.log.clear();
  plugin->Parameter("warm").setValueNotifyingHost(0.0f);
  recorder.log.clear();
  presets().Undo();  // The other is back already.
  EXPECT_EQ(recorder.log, "(0)");
  for (auto* parameter : plugin->processor->getParameters()) parameter->removeListener(&recorder);
}

// ------------------------------------------------------------------ attachments

const Attachment kBell{"bell.wav", "QmVsbA=="}, kDrip{"drip.wav", "RHJpcA=="};

TEST_F(PresetsTest, AProjectCarriesWhatIsAttached) {
  presets().Attach(kBell);
  const auto session = presets().Session();
  const auto other = Open();
  EXPECT_EQ(other->presets.attachment(), Attachment{});
  ASSERT_TRUE(other->presets.Restore(*session));
  EXPECT_EQ(other->presets.attachment(), kBell);
}

TEST_F(PresetsTest, AProjectWithNothingAttachedTakesAwayWhatWas) {
  const auto bare = presets().Session();
  presets().Attach(kBell);
  ASSERT_TRUE(presets().Restore(*bare));
  EXPECT_EQ(presets().attachment(), Attachment{});
  // Nor does any of it linger in what is saved next.
  EXPECT_FALSE(presets().Session()->toString().contains(kBell.data));
}

TEST_F(PresetsTest, APresetOfYoursCarriesWhatIsAttached) {
  presets().Attach(kBell);
  ASSERT_EQ(presets().SaveAs("Bell"), Saved::kYes);
  presets().Attach(kDrip);
  ASSERT_EQ(presets().SaveAs("Drip"), Saved::kYes);
  ASSERT_TRUE(presets().Load({"Bell"}));
  EXPECT_EQ(presets().attachment(), kBell);
  EXPECT_FALSE(presets().Changed());
  ASSERT_TRUE(presets().Load({"Drip"}));
  EXPECT_EQ(presets().attachment(), kDrip);
}

TEST_F(PresetsTest, ABuiltInSoundLeavesWhatIsAttached) {
  presets().Attach(kBell);
  ASSERT_TRUE(presets().Load({"Loud", true}));
  EXPECT_EQ(presets().attachment(), kBell);
}

// One saved with nothing attached is something to do to whatever is.
TEST_F(PresetsTest, APresetOfYoursWithNothingAttachedLeavesWhatIs) {
  ASSERT_EQ(presets().SaveAs("Bare"), Saved::kYes);
  presets().Attach(kBell);
  ASSERT_TRUE(presets().Load({"Bare"}));
  EXPECT_EQ(presets().attachment(), kBell);
}

// For a plug-in whose sound is never without what is attached: nothing stands for something.
TEST_F(PresetsTest, APresetSavedWithNothingAttachedCarriesWhatNothingStandsFor) {
  presets().OnAttachment([](const Attachment&) {}, {}, kBell);
  ASSERT_EQ(presets().SaveAs("Bare"), Saved::kYes);
  EXPECT_EQ(presets().attachment(), Attachment{}) << "Saving attaches nothing";
  presets().Attach(kDrip);
  ASSERT_TRUE(presets().Load({"Bare"}));
  EXPECT_EQ(presets().attachment(), kBell);
  EXPECT_FALSE(presets().Changed());
  // And a project.
  presets().Attach({});
  const auto bare = presets().Session();
  presets().Attach(kDrip);
  ASSERT_TRUE(presets().Restore(*bare));
  EXPECT_EQ(presets().attachment(), kBell);
}

TEST_F(PresetsTest, SettingsOfWhatIsAttachedStayWithIt) {
  presets().OnAttachment([](const Attachment&) {}, {"warm"});
  auto& warm = plugin->Parameter("warm");
  const auto set = [&](float value) { plugin->SetAll(value); };
  set(0.6f);
  ASSERT_EQ(presets().SaveAs("Bare"), Saved::kYes);
  presets().Attach(kBell);
  set(0.7f);
  ASSERT_EQ(presets().SaveAs("Bell"), Saved::kYes);
  // Whatever the sound says of them.
  for (const Preset& preset : {Preset{"Plain", true}, {"Both", true}, {"Bare"}}) {
    set(0.8f);
    ASSERT_TRUE(presets().Load(preset));
    EXPECT_NEAR(warm.getValue(), 0.8f, 1e-4f) << preset.name;
    EXPECT_LT(loud().getValue(), 0.7f) << preset.name;
    EXPECT_FALSE(presets().Changed()) << preset.name;
  }
  // One with something attached brings its own.
  ASSERT_TRUE(presets().Load({"Bell"}));
  EXPECT_NEAR(warm.getValue(), 0.7f, 1e-4f);
  // And with nothing attached, they are settings like the rest.
  presets().Attach({});
  ASSERT_TRUE(presets().Load({"Plain", true}));
  EXPECT_EQ(warm.getValue(), 0.0f);
}

TEST_F(PresetsTest, TheDiceLeaveWhatIsAttached) {
  presets().Attach(kBell);
  presets().Randomize(1.0f, 1);
  EXPECT_EQ(presets().attachment(), kBell);
  presets().Undo();
  EXPECT_EQ(presets().attachment(), kBell);
}

TEST_F(PresetsTest, AttachingChangesTheSoundUntilItIsSaved) {
  ASSERT_EQ(presets().SaveAs("Mine"), Saved::kYes);
  EXPECT_FALSE(presets().Changed());
  presets().Attach(kBell);
  EXPECT_TRUE(presets().Changed());
  const auto other = Open();
  ASSERT_TRUE(other->presets.Restore(*presets().Session()));
  EXPECT_TRUE(other->presets.Changed());
  ASSERT_EQ(presets().Save(), Saved::kYes);
  EXPECT_FALSE(presets().Changed());
}

// Working one out can take a while.
TEST_F(PresetsTest, SaysWhatIsAttachedOnlyWhenItIsAnother) {
  presets().Attach(kBell);
  std::vector<juce::String> heard;
  presets().OnAttachment([&](const Attachment& now) { heard.push_back(now.name); });
  presets().Attach(kBell);
  presets().Restore(*presets().Session());
  presets().Attach(kDrip);
  presets().Load({"Plain", true});
  presets().Attach({});
  EXPECT_EQ(heard, (std::vector<juce::String>{"bell.wav", "drip.wav", ""}));
}

// Which is made before anyone can listen.
TEST_F(PresetsTest, TheDefaultPresetsAttachmentIsHeardOf) {
  presets().Attach(kBell);
  ASSERT_EQ(presets().SaveAs(Presets::kDefault), Saved::kYes);
  const auto other = Open();
  Attachment heard;
  other->presets.OnAttachment([&](const Attachment& now) { heard = now; });
  EXPECT_EQ(heard, kBell);
}

TEST_F(PresetsTest, TheHostHearsOfAnAttachment) {
  struct Host : juce::AudioProcessorListener {
    void audioProcessorParameterChanged(juce::AudioProcessor*, int, float) override {}
    void audioProcessorChanged(juce::AudioProcessor*, const ChangeDetails& details) override {
      changes += details.nonParameterStateChanged;
    }
    int changes = 0;
  } host;
  plugin->processor->addListener(&host);
  presets().Attach(kBell);
  EXPECT_EQ(host.changes, 1);
  plugin->processor->removeListener(&host);
}

}  // namespace
}  // namespace audio
