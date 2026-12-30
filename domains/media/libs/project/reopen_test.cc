#include <gtest/gtest.h>

#include <cstdlib>
#include <memory>
#include <vector>

#include "domains/media/libs/engine/loader.h"
#include "domains/media/libs/project/project.h"

// A project and a real plug-in, from one session to the next.
namespace project {
namespace {

constexpr int kRate = 48000, kBlock = 512;

juce::File Runfile(const char* variable) {
  return juce::File::getCurrentWorkingDirectory().getChildFile(std::getenv(variable));
}

class ReopenTest : public ::testing::Test {
 protected:
  void SetUp() override {
    juce::OwnedArray<juce::PluginDescription> found;
    format.findAllTypesForFile(found, Runfile("EXAMPLE").getFullPathName());
    ASSERT_EQ(found.size(), 1);
    installed.addType(*found[0]);
  }
  ~ReopenTest() override { folder.deleteRecursively(); }

  // The first track's instrument with its saved sound, if it is installed.
  std::unique_ptr<juce::AudioPluginInstance> Load(const Project& song) {
    const auto& saved = *song.tracks.at(0).instrument;
    const auto plugin = Find(saved, installed);
    if (!plugin) return nullptr;
    juce::String error;
    auto loaded = engine::Load(format, *plugin, kRate, kBlock, error);
    EXPECT_NE(loaded, nullptr) << error;
    if (loaded != nullptr)
      loaded->setStateInformation(saved.settings.getData(),
                                  static_cast<int>(saved.settings.getSize()));
    return loaded;
  }

  static juce::AudioProcessorParameter* Control(juce::AudioPluginInstance& plugin,
                                                const juce::String& name) {
    for (auto* parameter : plugin.getParameters())
      if (parameter->getName(100) == name) return parameter;
    ADD_FAILURE() << "no " << name;
    return nullptr;
  }

  static std::vector<float> Play(juce::AudioPluginInstance& plugin) {
    juce::AudioBuffer<float> audio(plugin.getTotalNumOutputChannels(), kBlock);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 60, juce::uint8{100}), 0);
    std::vector<float> heard;
    for (int block = 0; block < 4; ++block) {
      audio.clear();
      plugin.processBlock(audio, midi);
      midi.clear();
      heard.insert(heard.end(), audio.getReadPointer(0), audio.getReadPointer(0) + kBlock);
    }
    return heard;
  }

  const juce::ScopedJuceInitialiser_GUI juce_;
  juce::VST3PluginFormatHeadless format;
  juce::KnownPluginList installed;
  const juce::File folder =
      juce::File(std::getenv("TEST_TMPDIR")).getNonexistentChildFile("song", "");
};

TEST_F(ReopenTest, AMissingPluginGetsItsSoundBackWhenItReturns) {
  Project song{{{"Lead", Describe(installed.getTypes()[0])}}};
  const auto before = Load(song);
  ASSERT_NE(before, nullptr);
  const auto plain = Play(*before);
  Control(*before, "Pitch")->setValue(0.9f);
  before->getStateInformation(song.tracks[0].instrument->settings);
  ASSERT_TRUE(Save(song, folder).wasOk());

  // On a computer without it: named, renamed and saved.
  Project without;
  ASSERT_TRUE(Open(folder, without).wasOk());
  EXPECT_EQ(Missing(without, {}).joinIntoString(" "), "Example");
  without.tracks[0].name = "Renamed";
  ASSERT_TRUE(Save(without, folder).wasOk());

  Project again;
  ASSERT_TRUE(Open(folder, again).wasOk());
  EXPECT_EQ(again.tracks[0].name, "Renamed");
  EXPECT_TRUE(Missing(again, installed).isEmpty());
  const auto after = Load(again);
  ASSERT_NE(after, nullptr);
  const auto expected = Play(*Load(song)), actual = Play(*after);
  EXPECT_NE(expected, plain);  // Or the rest shows nothing.
  EXPECT_EQ(actual, expected);
}

// Saved on Linux by the first version. Never save it again: projects like it are out there.
TEST_F(ReopenTest, TheFirstVersionStillOpens) {
  Project song;
  const auto result = Open(Runfile("FIRST").getParentDirectory(), song);
  ASSERT_TRUE(result.wasOk()) << result.getErrorMessage();
  EXPECT_EQ(song.tracks.at(0).name, "Lead");
  const auto plugin = Load(song);
  ASSERT_NE(plugin, nullptr);
  EXPECT_NEAR(Control(*plugin, "Pitch")->getValue(), 0.75f, 1e-3f);
}

}  // namespace
}  // namespace project
