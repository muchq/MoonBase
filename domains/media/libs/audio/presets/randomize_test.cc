#include "domains/media/libs/audio/presets/randomize.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <memory>
#include <set>
#include <vector>

namespace audio {
namespace {

constexpr int kSeeds = 400;

std::unique_ptr<juce::RangedAudioParameter> Knob(const char* id, float low, float high,
                                                 float initial, float centre) {
  juce::NormalisableRange<float> range(low, high);
  range.setSkewForCentre(centre);
  return std::make_unique<juce::AudioParameterFloat>(juce::ParameterID(id, 1), id, range, initial);
}

class RandomizeTest : public ::testing::Test {
 protected:
  // The whole sound a seed gives, in each parameter's own units.
  Sound Rolled(float amount, std::uint32_t seed) const {
    Sound sound;
    const auto moved = Roll(state, chances, amount, seed);
    for (size_t i = 0; i < moved.size(); ++i) {
      const auto& parameter = dynamic_cast<const juce::RangedAudioParameter&>(
          *processor.getParameters()[static_cast<int>(i)]);
      sound[parameter.getParameterID()] = parameter.convertFrom0to1(moved[i]);
    }
    return sound;
  }
  static int Used(const Sound& sound) {
    return static_cast<int>(std::ranges::count_if(
        sound, [](const auto& each) { return each.first.startsWith("way") && each.second != 0; }));
  }

  juce::ScopedJuceInitialiser_GUI juce_;
  juce::AudioProcessorGraph processor;
  juce::AudioProcessorValueTreeState state{
      processor,
      nullptr,
      "Drum",
      {Knob("tone", 20, 20000, 5000, 600), Knob("drive", 0, 24, 0, 12), Knob("tune", -12, 12, 3, 0),
       std::make_unique<juce::AudioParameterChoice>(juce::ParameterID("shape", 1), "Shape",
                                                    juce::StringArray{"A", "B", "C", "D"}, 3),
       Knob("way_1", -10, 10, 5, 0), Knob("way_2", -10, 10, 0, 0), Knob("way_3", -10, 10, 0, 0),
       Knob("way_4", -10, 10, 0, 0), Knob("way_5", -10, 10, 9, 0)}};
  Chances chances{.spans = {{"tone", 100, 2000}, {"drive", 0, 12, 3}},
                  .picks = {{"shape", Chances::InOrder({3, 1, 0, 0})}},
                  .ways = {{"way_1", 2}, {"way_2", 2}, {"way_3", 2}, {"way_4", 2}, {"way_5", 0}},
                  .kept = {"tune"}};
};

TEST_F(RandomizeTest, ASeedAlwaysGivesTheSameSound) {
  EXPECT_EQ(Rolled(1, 7), Rolled(1, 7));
  std::set<float> tones;
  for (int seed = 0; seed < kSeeds; ++seed) tones.insert(Rolled(1, seed)["tone"]);
  EXPECT_GT(tones.size(), kSeeds - 10u);
}

TEST_F(RandomizeTest, ASpanIsCoveredEvenlyAlongTheKnob) {
  const auto& tone = *state.getParameter("tone");
  const float low = tone.convertTo0to1(100), high = tone.convertTo0to1(2000);
  std::array<int, 4> quarters{};
  for (int seed = 0; seed < kSeeds; ++seed) {
    const float along = (tone.convertTo0to1(Rolled(1, seed)["tone"]) - low) / (high - low);
    ASSERT_GE(along, -1e-4f);
    ASSERT_LE(along, 1.0001f);
    ++quarters[static_cast<size_t>(std::clamp(along * 4, 0.0f, 3.0f))];
  }
  for (const int count : quarters) EXPECT_NEAR(count, kSeeds / 4, kSeeds / 12);
}

TEST_F(RandomizeTest, ALeanKeepsItLow) {
  int low = 0;
  for (int seed = 0; seed < kSeeds; ++seed) low += Rolled(1, seed)["drive"] < 1.5f;
  EXPECT_NEAR(low, kSeeds / 2, kSeeds / 12);  // The cube root of an eighth.
}

TEST_F(RandomizeTest, PicksFollowTheirWeights) {
  std::map<float, int> shapes;
  for (int seed = 0; seed < kSeeds; ++seed) ++shapes[Rolled(1, seed)["shape"]];
  EXPECT_EQ(shapes.size(), 2u);
  EXPECT_NEAR(shapes[0], kSeeds * 3 / 4, kSeeds / 12);
}

TEST_F(RandomizeTest, OneToThreeRoutesAreUsedAndTheRestCleared) {
  std::map<int, int> counts;
  for (int seed = 0; seed < kSeeds; ++seed) {
    const auto sound = Rolled(1, seed);
    ++counts[Used(sound)];
    EXPECT_EQ(sound.at("way_5"), 0);
    for (const char* id : {"way_1", "way_2", "way_3", "way_4"}) {
      EXPECT_LE(sound.at(id), 2.001f);
      if (sound.at(id) != 0) EXPECT_GE(sound.at(id), 0.399f);  // Enough to hear.
    }
  }
  for (int used = 1; used <= 3; ++used) EXPECT_GT(counts[used], kSeeds / 6) << used;
  EXPECT_EQ(counts.size(), 3u);
}

TEST_F(RandomizeTest, WhatIsKeptOrUnlistedStays) {
  chances.spans.pop_back();
  for (int seed = 0; seed < kSeeds; ++seed) {
    const auto sound = Rolled(1, seed);
    EXPECT_EQ(sound.at("tune"), 3);
    EXPECT_EQ(sound.at("drive"), 0);
  }
}

TEST_F(RandomizeTest, ALittleStaysNear) {
  const auto before = Rolled(0, 0);
  bool moved = false;
  for (int seed = 0; seed < kSeeds; ++seed) {
    for (const auto& [id, value] : Rolled(0.1f, seed)) {
      const auto& parameter = *state.getParameter(id);
      EXPECT_NEAR(parameter.convertTo0to1(value), parameter.convertTo0to1(before.at(id)), 0.1001f)
          << id;
      moved = moved || value != before.at(id);
    }
  }
  EXPECT_TRUE(moved);
}

TEST_F(RandomizeTest, UpToAHalfLeavesPicksAndRoutes) {
  for (int seed = 0; seed < kSeeds; ++seed)
    for (const float amount : {0.1f, 0.5f}) {
      const auto sound = Rolled(amount, seed);
      EXPECT_EQ(sound.at("shape"), 3);
      EXPECT_NEAR(sound.at("way_1"), 5, 1e-3f);
      EXPECT_EQ(Used(sound), 2);
    }
}

TEST_F(RandomizeTest, PastAHalfPicksAndRoutesGoAllTheWayOrNotAtAll) {
  int picked = 0, routed = 0;
  for (int seed = 0; seed < kSeeds; ++seed) {
    const auto sound = Rolled(0.75f, seed);
    if (sound.at("shape") != 3) {
      EXPECT_LE(sound.at("shape"), 1);
      ++picked;
    }
    if (sound.at("way_5") == 0) {
      EXPECT_LE(sound.at("way_1"), 2.001f);
      ++routed;
    } else {
      EXPECT_NEAR(sound.at("way_1"), 5, 1e-3f);
      EXPECT_NEAR(sound.at("way_5"), 9, 1e-3f);
    }
  }
  EXPECT_NEAR(picked, kSeeds / 2, kSeeds / 12);
  EXPECT_NEAR(routed, kSeeds / 2, kSeeds / 12);
}

TEST_F(RandomizeTest, NothingMovesForNothing) {
  std::vector<float> before;
  for (const auto* parameter : processor.getParameters()) before.push_back(parameter->getValue());
  EXPECT_EQ(Roll(state, chances, 0, 1), before);
}

// A small amount goes toward a sound that makes sense, but only that far.
TEST_F(RandomizeTest, OnlyTheNewSoundIsMended) {
  chances.mend = [](Sound& sound) {
    EXPECT_EQ(sound.size(), 9u);  // All of it, moved or not.
    sound["tone"] = sound["shape"] == 3 ? 20.0f : 40.0f;
  };
  EXPECT_NEAR(Rolled(1, 1)["tone"], 40, 0.1f);
  const auto& tone = *state.getParameter("tone");
  const float from = tone.convertTo0to1(5000), to = tone.convertTo0to1(20);
  EXPECT_NEAR(tone.convertTo0to1(Rolled(0.25f, 1)["tone"]), from + 0.25f * (to - from), 1e-3f);
}

}  // namespace
}  // namespace audio
