#include "domains/media/libs/engine/loader.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <utility>
#include <vector>

#include "domains/media/libs/engine/testing/instrument.h"

namespace engine {
namespace {

// <Name>_host_test has the rest: every plug-in here goes through Load.
TEST(LoaderTest, SaysWhyAPluginIsNotThere) {
  const juce::ScopedJuceInitialiser_GUI juce;
  juce::VST3PluginFormatHeadless format;
  juce::PluginDescription gone;
  gone.pluginFormatName = "VST3";
  gone.fileOrIdentifier = "/nonexistent/Gone.vst3";
  juce::String error;
  EXPECT_EQ(Load(format, gone, 48000, 512, error), nullptr);
  EXPECT_TRUE(error.isNotEmpty());
}

class Listener final : public testing::Instrument {
 public:
  Listener(const std::vector<int>& takes, bool on)
      : Instrument(
            BusesProperties()
                .withInput("In", juce::AudioChannelSet::stereo())
                .withInput("Sidechain", juce::AudioChannelSet::canonicalChannelSet(takes[0]), on)
                .withOutput("Out", juce::AudioChannelSet::stereo())),
        takes_(takes) {}
  bool isBusesLayoutSupported(const BusesLayout& layout) const override {
    return std::ranges::count(takes_, layout.getNumChannels(true, 1)) > 0;
  }
  void prepareToPlay(double, int) override { ++prepared; }
  void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
  int hears() const { return getChannelCountOfBus(true, 1); }

  int prepared = 0;

 private:
  const std::vector<int> takes_;  // The channels of its sidechain, or 0 for off.
};

TEST(LoaderTest, ASidechainHasBothSidesIfItCan) {
  Listener both({2, 1, 0}, false), one({1, 0}, false);
  for (auto* const each : {&both, &one}) {
    ASSERT_TRUE(HasSidechain(*each));
    ASSERT_EQ(each->hears(), 0);
    SetSidechain(*each, true, 48000, 64);
    EXPECT_GT(each->prepared, 0);
  }
  EXPECT_EQ(both.hears(), 2);
  EXPECT_EQ(one.hears(), 1);
}

TEST(LoaderTest, ASidechainThatIsOnAtFirstCanBeTurnedOff) {
  Listener listener({2, 0}, true);
  ASSERT_EQ(listener.hears(), 2);
  SetSidechain(listener, true, 48000, 64);
  EXPECT_EQ(listener.prepared, 0);  // It is already.
  SetSidechain(listener, false, 48000, 64);
  EXPECT_EQ(listener.hears(), 0);
}

TEST(LoaderTest, OneThatRefusesIsReadyAsItWas) {
  Listener never({0}, false), always({2}, true);
  SetSidechain(never, true, 48000, 64);
  EXPECT_EQ(never.hears(), 0);
  EXPECT_GT(never.prepared, 0);
  SetSidechain(always, false, 48000, 64);
  EXPECT_EQ(always.hears(), 2);
  EXPECT_GT(always.prepared, 0);
}

class Shaper final : public testing::Instrument {
 public:
  explicit Shaper(int most, bool envelope = true)
      : Instrument(BusesProperties()
                       .withOutput("Out", juce::AudioChannelSet::stereo())
                       .withOutput("Envelope", juce::AudioChannelSet::mono(), false)
                       .withOutput("Wave", juce::AudioChannelSet::stereo(), false)),
        most_(most),
        envelope_(envelope) {}
  bool isBusesLayoutSupported(const BusesLayout& layout) const override {
    return layout.getNumChannels(false, 0) + layout.getNumChannels(false, 1) +
                   layout.getNumChannels(false, 2) <=
               most_ &&
           (envelope_ || layout.getNumChannels(false, 1) == 0);
  }
  void prepareToPlay(double, int) override { ++prepared; }
  void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}

  int prepared = 0;

 private:
  const int most_;
  const bool envelope_;
};

TEST(LoaderTest, TurnsOnTheOutputsThatAreOffAtFirstAndOffAgain) {
  Shaper shaper(5);
  ASSERT_TRUE(HasOutputsToSet(shaper, true));
  ASSERT_EQ(shaper.getTotalNumOutputChannels(), 2);
  SetOutputs(shaper, true, 48000, 64);
  EXPECT_EQ(shaper.getTotalNumOutputChannels(), 5);
  EXPECT_FALSE(HasOutputsToSet(shaper, true));
  const int prepared = shaper.prepared;
  EXPECT_GT(prepared, 0);
  SetOutputs(shaper, true, 48000, 64);
  EXPECT_EQ(shaper.prepared, prepared);  // They are already.
  ASSERT_TRUE(HasOutputsToSet(shaper, false));
  SetOutputs(shaper, false, 48000, 64);
  EXPECT_EQ(shaper.getTotalNumOutputChannels(), 2);
  EXPECT_GT(shaper.prepared, prepared);
  EXPECT_FALSE(HasOutputsToSet(shaper, false));
}

TEST(LoaderTest, TurnsOnThoseThatItCan) {
  Shaper one(4), none(2), last(5, false);
  SetOutputs(one, true, 48000, 64);
  EXPECT_EQ(one.getTotalNumOutputChannels(), 3);
  SetOutputs(none, true, 48000, 64);
  EXPECT_EQ(none.getTotalNumOutputChannels(), 2);
  EXPECT_GT(none.prepared, 0);
  SetOutputs(last, true, 48000, 64);
  EXPECT_EQ(last.getTotalNumOutputChannels(), 4);
}

// Made the way JUCE makes one of each parameter of a VST3.
class Hosted final : public juce::AudioPluginInstance {
 public:
  struct Parameter final : juce::HostedAudioProcessorParameter {
    explicit Parameter(juce::String its) : name(std::move(its)) {}
    float getValue() const override { return 0.0f; }
    void setValue(float) override {}
    float getDefaultValue() const override { return 0.0f; }
    juce::String getName(int) const override { return name; }
    juce::String getLabel() const override { return {}; }
    float getValueForText(const juce::String&) const override { return 0.0f; }
    juce::String getParameterID() const override { return name; }

    const juce::String name;
  };

  explicit Hosted(const juce::StringArray& names) {
    for (const auto& name : names) addHostedParameter(std::make_unique<Parameter>(name));
  }
  const juce::String getName() const override { return "Hosted"; }
  void fillInPluginDescription(juce::PluginDescription&) const override {}
  void prepareToPlay(double, int) override {}
  void releaseResources() override {}
  void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
  double getTailLengthSeconds() const override { return 0.0; }
  bool acceptsMidi() const override { return true; }
  bool producesMidi() const override { return false; }
  juce::AudioProcessorEditor* createEditor() override { return nullptr; }
  bool hasEditor() const override { return false; }
  int getNumPrograms() override { return 1; }
  int getCurrentProgram() override { return 0; }
  void setCurrentProgram(int) override {}
  const juce::String getProgramName(int) override { return {}; }
  void changeProgramName(int, const juce::String&) override {}
  void getStateInformation(juce::MemoryBlock&) override {}
  void setStateInformation(const void*, int) override {}
};

// DPF and LSP have one of each controller on each channel, 2,000 of them, before or after their
// own.
TEST(LoaderTest, AMidiControllerIsNoKnob) {
  const Hosted hosted({"MIDI Ch. 1 CC 0", "MIDI Ch. 16 CC 129", "MIDI CC=127 | C=15", "Cutoff",
                       "MIDI Channel", "Accent", "CC"});
  juce::StringArray names;
  for (const auto* const each : Automatable(hosted)) names.add(each->getName(64));
  EXPECT_EQ(names.joinIntoString(", "), "Cutoff, MIDI Channel, Accent, CC");
}

}  // namespace
}  // namespace engine
