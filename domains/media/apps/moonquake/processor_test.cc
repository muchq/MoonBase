#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

#include "domains/media/apps/moonquake/chances.h"
#include "domains/media/apps/moonquake/factory_sounds.h"
#include "domains/media/apps/moonquake/kick.h"
#include "domains/media/apps/moonquake/parameters.h"
#include "domains/media/libs/audio/testing/plugin_test.h"
#include "domains/media/libs/audio/testing/signal.h"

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
  // At full level.
  void LoadPsyKick() {
    const auto psy = std::ranges::find(FactorySounds(), juce::String("Psy Kick"),
                                       [](const auto& sound) { return juce::String(sound.name); });
    ASSERT_NE(psy, FactorySounds().end());
    for (const auto& [id, value] : psy->settings) Set(id, value);
    Set(id::kLevel, 0.0f);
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

TEST_F(KickPluginTest, EveryChoiceIsTheOneItIsCalled) {
  juce::AudioProcessorGraph host;
  juce::AudioProcessorValueTreeState state(host, nullptr, "Moonquake", CreateParameters());
  const PatchReader reader(state);
  const auto set = [&](const char* id, const char* name) {
    auto& parameter = *state.getParameter(id);
    parameter.setValueNotifyingHost(parameter.getValueForText(name));
    EXPECT_EQ(parameter.getCurrentValueAsText(), name);
    return reader.Read();
  };
  EXPECT_EQ(set(id::kHarmonicsType, "Square").overtones, Overtones::kSquare);
  EXPECT_EQ(set(id::kHarmonicsType, "Saw").overtones, Overtones::kSaw);
  EXPECT_EQ(set(id::kHarmonicsType, "Triangle").overtones, Overtones::kTriangle);
  EXPECT_EQ(set(id::kClickType, "Tick").click_type, ClickType::kTick);
  EXPECT_EQ(set(id::kClickType, "Noise").click_type, ClickType::kNoise);
  EXPECT_EQ(set(id::kDriveType, "Hard").drive_type, DriveType::kHard);
  EXPECT_EQ(set(id::kDriveType, "Fold").drive_type, DriveType::kFold);
  EXPECT_EQ(set(id::kDriveType, "Soft").drive_type, DriveType::kSoft);
  EXPECT_TRUE(set(id::kKeyTrack, "On").key_track);
  EXPECT_FALSE(set(id::kKeyTrack, "Off").key_track);
}

// Projects store them.
TEST_F(KickPluginTest, ParameterIdsAndChoicesAreStable) {
  juce::StringArray ids, choices;
  for (auto* parameter : plugin->getParameters()) {
    ids.add(dynamic_cast<juce::RangedAudioParameter&>(*parameter).getParameterID());
    if (const auto* choice = dynamic_cast<juce::AudioParameterChoice*>(parameter))
      choices.add(ids[ids.size() - 1] + ": " + choice->choices.joinIntoString("|"));
  }
  EXPECT_EQ(ids.joinIntoString(" "),
            "tune drop drop_time drop_curve tail key_track harmonics_type harmonics attack hold "
            "decay decay_curve click_type click click_tone click_decay drive_type drive velocity "
            "level dip_time dip_start dip_level dip_rise");
  EXPECT_EQ(choices.joinIntoString("\n"),
            "key_track: Off|On\n"
            "harmonics_type: Triangle|Square|Saw\n"
            "click_type: Tick|Noise\n"
            "drive_type: Soft|Hard|Fold");
}

constexpr std::array kAdded{id::kDipTime, id::kDipStart, id::kDipLevel, id::kDipRise};

TEST_F(KickPluginTest, LaterParametersHaveLaterVersions) {
  for (auto* parameter : plugin->getParameters()) {
    const auto id = dynamic_cast<juce::RangedAudioParameter&>(*parameter).getParameterID();
    const bool added = std::ranges::any_of(kAdded, [&](const char* each) { return id == each; });
    EXPECT_EQ(parameter->getVersionHint(), added ? 2 : 1) << id;
  }
}

TEST_F(KickPluginTest, AnOlderSessionOpensAsItSounded) {
  ASSERT_EQ(Parameter(id::kDipTime).getDefaultValue(), 0.0f);  // As it was before there was one.
  const auto before = Hear(kRate, At(0, Note(36)));
  juce::MemoryBlock saved;
  plugin->getStateInformation(saved);
  const auto xml =
      juce::AudioProcessor::getXmlFromBinary(saved.getData(), static_cast<int>(saved.getSize()));
  for (const char* id : kAdded) {
    auto* const later = xml->getChildByAttribute("id", id);
    ASSERT_NE(later, nullptr) << id;
    xml->removeChildElement(later, true);
    Parameter(id).setValueNotifyingHost(0.4f);
  }
  EXPECT_NE(Hear(kRate, At(0, Note(36))), before);
  juce::AudioProcessor::copyXmlToBinary(*xml, saved);
  plugin->setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
  plugin->reset();
  EXPECT_EQ(Hear(kRate, At(0, Note(36))), before);
}

TEST_F(KickPluginTest, ADipTooQuickToHearIsNone) {
  const auto time = [&](float seconds) {
    Set(id::kDipTime, seconds);
    return Parameter(id::kDipTime).convertFrom0to1(Parameter(id::kDipTime).getValue());
  };
  EXPECT_EQ(time(1e-7f), 0.0f);
  EXPECT_EQ(time(0.9f * kShortestDip), 0.0f);
  EXPECT_NEAR(time(1.1f * kShortestDip), 1.1f * kShortestDip, 1e-5f);
  EXPECT_NEAR(time(0.5f), 0.5f, 1e-5f);
}

// Or a kick a little like this one would lose its front.
TEST_F(KickPluginTest, OnlyDiceThatGoFarMakeADip) {
  juce::AudioProcessorGraph host;
  const juce::AudioProcessorValueTreeState state(host, nullptr, "Moonquake", CreateParameters());
  const auto at = static_cast<size_t>(state.getParameter(id::kDipTime)->getParameterIndex());
  const auto dips = [&](float amount) {
    int count = 0;
    for (std::uint32_t seed = 0; seed < 300; ++seed)
      count += audio::Roll(state, NewSounds(), amount, seed)[at] > 0.0f;
    return count;
  };
  EXPECT_EQ(dips(0.1f), 0);
  EXPECT_EQ(dips(0.5f), 0);
  EXPECT_GT(dips(1.0f), 30);
  EXPECT_LT(dips(1.0f), 150);
}

TEST_F(KickPluginTest, PitchWheelBendsTwoSemitones) {
  Set(id::kTune, 100.0f);
  Set(id::kDrop, 0.0f);
  Set(id::kHold, 0.5f);
  Set(id::kDecay, 3.0f);
  Set(id::kClick, 0.0f);
  const auto cycles = [&](int wheel) {
    plugin->reset();
    auto midi = At(0, juce::MidiMessage::pitchWheel(1, wheel));
    midi.addEvent(Note(36), 0);
    const auto out = Hear(kRate, midi);
    int count = 0;
    for (size_t i = 1; i < out.size(); ++i) count += out[i - 1] < 0 && out[i] >= 0;
    return count;
  };
  EXPECT_NEAR(cycles(8192), 100, 1);
  EXPECT_NEAR(cycles(0), 89, 1);
  EXPECT_NEAR(cycles(16383), 112, 1);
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

// Or a host that stops there cuts it off.
TEST_F(KickPluginTest, TheTailCoversAHitLongerThanTheKnobsNowSay) {
  Set(id::kHold, 0.0f);
  Set(id::kDecay, 3.0f);
  Hear(kRate / 10, At(0, Note(36)));
  Set(id::kDecay, 0.02f);
  EXPECT_NEAR(plugin->getTailLengthSeconds(), 2.9, 0.01);
  Hear(kRate);
  EXPECT_NEAR(plugin->getTailLengthSeconds(), 1.9, 0.01);
  plugin->reset();
  EXPECT_NEAR(plugin->getTailLengthSeconds(), 0.02, 0.001);
  Hear(512, At(0, Note(36)));
  Set(id::kDecay, 2.0f);
  EXPECT_NEAR(plugin->getTailLengthSeconds(), 2.0, 0.01);
}

TEST_F(KickPluginTest, TuneReadsAsHertzAndTheNearestNote) {
  Set(id::kTune, 49.0f);
  EXPECT_EQ(Parameter(id::kTune).getCurrentValueAsText(), "49.0 Hz G");
  Set(id::kTune, 58.3f);
  EXPECT_EQ(Parameter(id::kTune).getCurrentValueAsText(), "58.3 Hz A#");
}

TEST_F(KickPluginTest, TuneSaysWhichSideOfTheNoteItIs) {
  Set(id::kTune, 50.0f);
  EXPECT_EQ(Parameter(id::kTune).getCurrentValueAsText(), "50.0 Hz G +");
  EXPECT_NEAR(Parameter(id::kTune).getValueForText("50.0 Hz G +"), Parameter(id::kTune).getValue(),
              1e-4f);
  Set(id::kTune, 48.0f);
  EXPECT_EQ(Parameter(id::kTune).getCurrentValueAsText(), "48.0 Hz G -");
}

// The kick it copies, by the peaks of its wave. Up and down take turns.
TEST_F(KickPluginTest, PsyKickHasTheWaveOfTheKickItCopies) {
  struct Peak {
    float ms, height;
  };
  constexpr std::array kPeaks{
      Peak{9.5f, 0.33f},  Peak{10.5f, 0.35f}, Peak{11.4f, 0.38f}, Peak{12.7f, 0.4f},
      Peak{14.0f, 0.44f}, Peak{15.5f, 0.47f}, Peak{17.1f, 0.54f}, Peak{19.0f, 0.6f},
      Peak{21.6f, 0.72f}, Peak{24.4f, 0.99f}, Peak{28.2f, 0.99f}, Peak{32.5f, 0.99f},
      Peak{38.1f, 1.0f},  Peak{44.7f, 1.0f},  Peak{53.3f, 1.0f},  Peak{62.8f, 1.0f},
      Peak{72.5f, 1.0f},  Peak{81.7f, 0.59f}, Peak{89.8f, 0.15f}};
  LoadPsyKick();
  Set(id::kClick, 0.0f);  // Its wave is drawn without one.
  const auto heard = Hear(kRate / 2, At(0, Note(36)));

  const auto highest = [&](float from_ms, float to_ms, float sign) {
    float most = -1.0f;
    for (int i = juce::roundToInt(from_ms * kRate / 1000); i < to_ms * kRate / 1000; ++i)
      most = std::max(most, sign * heard[static_cast<size_t>(i)]);
    return most;
  };
  EXPECT_NEAR(highest(0.0f, 1.0f, 1.0f), 0.51f, 0.05f) << "at the front";
  for (size_t i = 0; i < kPeaks.size(); ++i) {
    const auto [ms, height] = kPeaks[i];
    const float near = 0.2f * (i == 0 ? kPeaks[1].ms - ms : ms - kPeaks[i - 1].ms);
    EXPECT_NEAR(highest(ms - near, ms + near, i % 2 == 0 ? 1.0f : -1.0f), height, 0.07f)
        << "at " << ms << " ms";
  }
  EXPECT_EQ(highest(94.0f, 400.0f, 1.0f), 0.0f);
  EXPECT_EQ(highest(94.0f, 400.0f, -1.0f), 0.0f);
}

// For the part of its fall that is higher than Drop goes.
TEST_F(KickPluginTest, PsyKicksClickOnlyBrightensTheFront) {
  constexpr size_t kFront = kRate * 6 / 1000;
  LoadPsyKick();
  const auto clicked = Hear(kRate / 2, At(0, Note(36)));
  Set(id::kClick, 0.0f);
  const auto plain = Hear(kRate / 2, At(0, Note(36)));

  const auto bright = [](const std::vector<float>& heard) {
    return audio::testing::Tone({heard.begin(), heard.begin() + kFront}, 6000.0f, kRate);
  };
  EXPECT_GT(bright(clicked), 5.0f * bright(plain));
  EXPECT_LT(audio::testing::Peak({clicked.begin(), clicked.begin() + kFront}), 0.75f)
      << "still quieter than what follows";
  EXPECT_TRUE(std::equal(clicked.begin() + kFront, clicked.end(), plain.begin() + kFront));
}

TEST_F(KickPluginTest, EveryBuiltInSoundIsLoudAndOver) {
  juce::AudioProcessorGraph host;
  juce::AudioProcessorValueTreeState state(host, nullptr, "Moonquake", CreateParameters());
  audio::Presets presets(state, FactorySounds(), juce::File("/nonexistent"));
  std::vector<std::vector<float>> heard;
  for (const auto& preset : presets.All()) {
    ASSERT_TRUE(presets.Load(preset));
    for (const auto& dial : kDials) Set(dial.id, *state.getRawParameterValue(dial.id));
    for (const char* choice : {id::kKeyTrack, id::kHarmonicsType, id::kClickType, id::kDriveType})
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
  EXPECT_EQ(heard.size(), 12u);
}

}  // namespace
}  // namespace moonquake
