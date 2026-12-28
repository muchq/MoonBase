#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

#include "domains/media/apps/moonquake/factory_sounds.h"
#include "domains/media/apps/moonquake/kick.h"
#include "domains/media/apps/moonquake/parameters.h"
#include "domains/media/libs/audio/testing/plugin_test.h"

namespace moonquake {
namespace {

using audio::testing::kRate;

class KickPluginTest : public audio::testing::PluginTest {
 protected:
  std::vector<float> Hear(int samples, const juce::MidiBuffer& midi = {}) {
    const auto audio = Render(samples, midi);
    return {audio.getReadPointer(0), audio.getReadPointer(0) + samples};
  }
  void Set(const juce::String& id, float value) {
    auto& parameter = Parameter(id);
    parameter.setValueNotifyingHost(parameter.convertTo0to1(value));
  }
};

TEST(PatchTest, TheParametersStartAsThePatchDoes) {
  const juce::ScopedJuceInitialiser_GUI juce;
  juce::AudioProcessorGraph host;
  const juce::AudioProcessorValueTreeState state(host, nullptr, "Moonquake", CreateParameters());
  const Patch read = PatchReader(state).Read(), initial;
  for (const auto& dial : kDials)
    EXPECT_NEAR(read.*dial.value, initial.*dial.value,
                1e-3f * (1.0f + std::abs(initial.*dial.value)))
        << dial.id;
  EXPECT_EQ(read.key_track, initial.key_track);
  EXPECT_EQ(read.overtones, initial.overtones);
  EXPECT_EQ(read.click_type, initial.click_type);
  EXPECT_EQ(read.drive_type, initial.drive_type);
}

TEST_F(KickPluginTest, AHitPlaysOutHoweverShortTheNote) {
  const auto held = Hear(kRate, At(0, Note(36)));
  juce::MidiBuffer tapped = At(0, Note(36));
  tapped.addEvent(juce::MidiMessage::noteOff(1, 36), 10);
  EXPECT_EQ(Hear(kRate, tapped), held);
}

TEST_F(KickPluginTest, AHitKeepsTheSoundItWasStruckWith) {
  const auto alone = Hear(kRate / 2, At(0, Note(36)));
  auto start = Hear(kRate / 10, At(0, Note(36)));
  Set(id::kTune, 100.0f);
  Set(id::kDecay, 2.0f);
  Set(id::kDrive, 24.0f);
  const auto rest = Hear(kRate / 2 - kRate / 10);
  start.insert(start.end(), rest.begin(), rest.end());
  EXPECT_EQ(start, alone);
  EXPECT_NE(Hear(kRate / 2, At(0, Note(36))), alone);  // The next one takes them up.
}

TEST_F(KickPluginTest, EveryKeyIsTheSameKickUntilKeyTrackIsOn) {
  const auto low = Hear(kRate, At(0, Note(36)));
  EXPECT_EQ(Hear(kRate, At(0, Note(60))), low);
  Set(id::kKeyTrack, 1.0f);
  EXPECT_EQ(Hear(kRate, At(0, Note(36))), low);
  EXPECT_NE(Hear(kRate, At(0, Note(60))), low);
}

TEST_F(KickPluginTest, TheTailIsWhatIsLeftOfTheKick) {
  Set(id::kHold, 0.1f);
  Set(id::kDecay, 0.5f);
  EXPECT_NEAR(plugin->getTailLengthSeconds(), 0.6, 1e-3);
}

TEST_F(KickPluginTest, TuneReadsAsHertzAndTheNearestNote) {
  Set(id::kTune, 49.0f);
  EXPECT_EQ(Parameter(id::kTune).getCurrentValueAsText(), "49.0 Hz G");
  Set(id::kTune, 58.3f);
  EXPECT_EQ(Parameter(id::kTune).getCurrentValueAsText(), "58.3 Hz A#");
}

TEST_F(KickPluginTest, EveryBuiltInSoundIsLoudAndOver) {
  juce::AudioProcessorGraph host;
  juce::AudioProcessorValueTreeState state(host, nullptr, "Moonquake", CreateParameters());
  audio::Presets presets(state, FactorySounds(), juce::File("/nonexistent"));
  std::vector<std::vector<float>> heard;
  for (const auto& preset : presets.All()) {
    ASSERT_TRUE(presets.Load(preset));
    for (const auto& dial : kDials) Set(dial.id, *state.getRawParameterValue(dial.id));
    for (const char* choice : {id::kKeyTrack, id::kOvertones, id::kClickType, id::kDriveType})
      Set(choice, *state.getRawParameterValue(choice));
    plugin->reset();
    heard.push_back(Hear(kRate / 2, At(0, Note(36))));
    const auto [low, high] = std::ranges::minmax(heard.back());
    EXPECT_GT(std::max(high, -low), 0.4f) << preset.name;
    EXPECT_EQ(std::ranges::count(heard, heard.back()), 1) << preset.name;
    EXPECT_LT(plugin->getTailLengthSeconds(), 2.0) << preset.name;
    Hear(2 * kRate);
    EXPECT_EQ(std::ranges::count(Hear(512), 0.0f), 512) << preset.name;
  }
  EXPECT_EQ(heard.size(), 11u);
}

}  // namespace
}  // namespace moonquake
