#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

#include "domains/media/libs/audio/plugin/plugin.h"
#include "domains/media/libs/audio/testing/plugin_test.h"

// What every synth's random sounds have to be, whatever it sounds like.
namespace audio::testing {
namespace {

constexpr int kSeeds = 300;

class RandomizeTest : public PluginTest {
 protected:
  Presets& presets() { return dynamic_cast<Plugin&>(*plugin).presets(); }
  const Chances& chances() { return presets().chances(); }

  std::map<juce::String, float> Values() {
    std::map<juce::String, float> values;
    for (auto* parameter : plugin->getParameters())
      values[dynamic_cast<juce::RangedAudioParameter&>(*parameter).getParameterID()] =
          parameter->getValue();
    return values;
  }

  // The sound, for a failure.
  juce::String Sound() {
    juce::String all;
    for (auto* parameter : plugin->getParameters()) {
      const auto& each = dynamic_cast<juce::RangedAudioParameter&>(*parameter);
      if (each.getValue() != each.getDefaultValue())
        all << ", " << each.getParameterID() << " " << each.getCurrentValueAsText();
    }
    return all;
  }

  struct Played {
    float loudest = 0.0f;  // Of any 50 ms, in decibels.
    float peak = 0.0f;
    float after = 0.0f;  // The peak once its release is over.
  };
  Played Play(int note) {
    // By its Time, as in step with the song its tail has minutes of room for a slower one.
    if (Values().contains("delay_sync")) Parameter("delay_sync").setValueNotifyingHost(0.0f);
    plugin->reset();
    Played played;
    const int window = kRate / 20;
    for (int i = 0; i < 10; ++i) {
      const auto audio = Render(window, i == 0 ? At(0, Note(note)) : juce::MidiBuffer());
      played.loudest = std::max(
          {played.loudest, audio.getRMSLevel(0, 0, window), audio.getRMSLevel(1, 0, window)});
      played.peak = std::max(played.peak, audio.getMagnitude(0, window));
    }
    played.loudest = juce::Decibels::gainToDecibels(played.loudest);
    const int tail = juce::roundToInt((plugin->getTailLengthSeconds() + 0.1) * kRate);
    played.peak =
        std::max(played.peak,
                 Render(tail, At(0, juce::MidiMessage::noteOff(1, note))).getMagnitude(0, tail));
    played.after = Render(512).getMagnitude(0, 512);
    return played;
  }
};

// So whoever adds one has to say what chance may do to it.
TEST_F(RandomizeTest, EveryParameterIsInOneOfTheLists) {
  std::multiset<juce::String> listed(chances().kept.begin(), chances().kept.end());
  for (const auto& span : chances().spans) listed.insert(span.id);
  for (const auto& pick : chances().picks) listed.insert(pick.id);
  for (const auto& way : chances().ways) listed.insert(way.id);
  for (const auto& [id, value] : Values()) {
    EXPECT_EQ(listed.count(id), 1u) << id;
    listed.erase(id);
  }
  for (const auto& id : listed) ADD_FAILURE() << "no parameter " << id;
}

TEST_F(RandomizeTest, TheListsFitTheParameters) {
  for (const auto& [id, low, high, lean] : chances().spans) {
    const auto range = Parameter(id).getNormalisableRange();
    EXPECT_TRUE(range.start <= low && low < high && high <= range.end) << id;
  }
  for (const auto& [id, options] : chances().picks) {
    const auto& parameter = Parameter(id);
    if (const auto* choice = dynamic_cast<const juce::AudioParameterChoice*>(&parameter))
      EXPECT_EQ(static_cast<int>(options.size()), choice->choices.size()) << id;
    float total = 0.0f;
    for (const auto& [value, weight] : options) {
      EXPECT_NEAR(parameter.convertFrom0to1(parameter.convertTo0to1(value)), value, 1e-3f) << id;
      total += weight;
    }
    EXPECT_GT(total, 0.0f) << id;
  }
}

// What would make it silent, out of tune, suddenly loud, or play another way.
TEST_F(RandomizeTest, HowItIsPlayedIsLeftAlone) {
  const auto before = Values();
  const std::set<juce::String> kept(chances().kept.begin(), chances().kept.end());
  for (const char* id : {"level", "tune", "glide", "glide_mode", "velocity", "voice_mode",
                         "key_track", "choke", "retrigger"})
    EXPECT_EQ(kept.contains(id), before.contains(id)) << id;
  for (int seed = 0; seed < kSeeds; ++seed) {
    presets().Randomize(1.0f, seed);
    const auto after = Values();
    for (const auto& id : kept) ASSERT_EQ(after.at(id), before.at(id)) << id;
  }
}

TEST_F(RandomizeTest, EveryNewSoundIsHeardUnclippedAndEnds) {
  const auto all = presets().All();
  float quietest = 0.0f, loudest = -100.0f;
  for (const auto& preset : all) {
    ASSERT_TRUE(presets().Load(preset));
    const float at = Play(48).loudest;
    quietest = std::min(quietest, at);
    loudest = std::max(loudest, at);
  }
  for (int seed = 0; seed < kSeeds; ++seed) {
    // From the first sound, or whichever is loaded. The level stays as that had it, so
    // only from the first is it known how loud to expect the new one.
    const auto from = seed % 2 == 0 ? 0 : static_cast<size_t>(seed) % all.size();
    ASSERT_TRUE(presets().Load(all[from]));
    presets().Randomize(1.0f, seed);
    const int note = 36 + 12 * (seed / 2 % 4);
    const auto played = Play(note);
    EXPECT_GT(played.loudest, quietest - (from == 0 ? 6.0f : 12.0f))
        << seed << " at " << note << Sound();
    if (from == 0) EXPECT_LT(played.loudest, loudest + 6.0f) << seed << " at " << note << Sound();
    EXPECT_LT(played.peak, 0.95f) << seed << " at " << note << Sound();
    // An effect rings on, but by the end of the tail it is 80 dB down.
    const auto now = Values();
    const auto on = [&](const char* id) { return now.contains(id) && now.at(id) > 0.0f; };
    const float most = on("delay_on") || on("reverb_on") ? 1e-4f * played.peak : 0.0f;
    EXPECT_LE(played.after, most) << seed << " at " << note << Sound();
  }
}

TEST_F(RandomizeTest, ALittleStaysNearAndUndoBringsItBack) {
  int moved = 0;
  for (const auto& preset : presets().All()) {
    for (int seed = 0; seed < 20; ++seed) {
      ASSERT_TRUE(presets().Load(preset));
      const auto before = Values();
      presets().Randomize(0.1f, seed);
      for (const auto& [id, value] : Values()) {
        ASSERT_NEAR(value, before.at(id), 0.101f) << preset.name << " " << id;
        moved += value != before.at(id);
      }
      EXPECT_TRUE(presets().Changed());
      presets().Undo();
      for (const auto& [id, value] : Values())
        ASSERT_NEAR(value, before.at(id), 1e-6f) << preset.name << " " << id;
      EXPECT_FALSE(presets().Changed());
    }
  }
  EXPECT_GT(moved, 0);
}

}  // namespace
}  // namespace audio::testing
