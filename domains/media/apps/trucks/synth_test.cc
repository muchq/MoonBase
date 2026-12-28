#include "domains/media/apps/trucks/synth.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "domains/media/apps/trucks/patch.h"
#include "domains/media/libs/audio/testing/signal.h"

namespace trucks {
namespace {

using audio::testing::LargestStep;
using audio::testing::Peak;
using audio::testing::Tone;
constexpr float kRate = 48000.0f;

struct Heard {
  std::vector<float> left, right;
};

class SynthTest : public ::testing::Test {
 protected:
  SynthTest() { synth.Prepare(kRate); }

  Heard Play(float seconds) {
    Heard heard;
    for (int i = 0; i < static_cast<int>(seconds * kRate); ++i) {
      const Frame frame = synth.Next(patch);
      heard.left.push_back(frame.left);
      heard.right.push_back(frame.right);
    }
    return heard;
  }
  std::vector<float> Hit(float seconds, int note = 60, float velocity = 1.0f) {
    synth.Silence();
    synth.NoteOn(note, velocity);
    return Play(seconds).left;
  }
  // Only this layer, wide open and with nothing else to hear.
  void Alone(Layer layer) {
    patch.levels = {};
    patch.levels[layer] = 0.5f;
    for (auto& filter : patch.filters)
      filter = {audio::FilterType::kLowPass, audio::FilterSlope::k12, 20000.0f, 0.0f};
  }

  Synth synth;
  Patch patch;
};

float Rms(const std::vector<float>& a) {
  float sum = 0.0f;
  for (float sample : a) sum += sample * sample;
  return std::sqrt(sum / static_cast<float>(a.size()));
}
std::vector<float> Part(const std::vector<float>& a, float from, float to) {
  return {a.begin() + static_cast<long>(from * kRate), a.begin() + static_cast<long>(to * kRate)};
}
float Brightness(const std::vector<float>& a) {
  std::vector<float> steps;
  for (size_t i = 1; i < a.size(); ++i) steps.push_back(a[i] - a[i - 1]);
  return Rms(steps) / Rms(a);
}

TEST_F(SynthTest, IsSilentUntilStruckAndOnceItHasPlayedOut) {
  EXPECT_EQ(Peak(Play(0.1f).left), 0.0f);
  synth.NoteOn(60, 1.0f);
  EXPECT_GT(Peak(Play(0.1f).left), 0.05f);
  Play(Length(patch));
  EXPECT_EQ(synth.sounding(), 0u);
  EXPECT_EQ(Peak(Play(0.1f).left), 0.0f);
}

TEST_F(SynthTest, PlaysOutHoweverShortTheNoteUnlessItChokes) {
  const auto released = [&] {
    synth.Silence();
    synth.NoteOn(60, 1.0f);
    Play(0.02f);
    synth.NoteOff(60);
    return Play(0.2f).left;
  };
  EXPECT_GT(Peak(Part(released(), 0.05f, 0.1f)), 0.01f);
  patch.choke = true;
  const auto choked = released();
  EXPECT_GT(Peak(Part(choked, 0.0f, 0.002f)), 0.01f);
  EXPECT_EQ(Peak(Part(choked, 0.02f, 0.2f)), 0.0f);
}

TEST_F(SynthTest, ChokingDoesNotClick) {
  Alone(kBoom);
  patch.choke = true;
  synth.NoteOn(60, 1.0f);
  Play(0.1f);
  synth.NoteOff(60);
  const auto out = Play(0.1f).left;
  EXPECT_GT(Peak(out), 0.03f);
  EXPECT_EQ(out.back(), 0.0f);
  EXPECT_LT(LargestStep(out), 0.03f);
}

// Of a sound with nothing sudden in it, on the same key or taking over another's voice.
TEST_F(SynthTest, StrikingAgainDoesNotClick) {
  Alone(kBoom);
  patch.drop_semitones = 0.0f;
  patch.contours[kBoom] = {.attack_s = 0.02f, .hold_s = 1.0f};
  synth.NoteOn(60, 1.0f);
  std::vector<float> out;
  for (int i = 0; i < 24; ++i) {
    synth.NoteOn(i % 3 == 0 ? 60 : 40 + i, 1.0f);
    for (float sample : Play(0.0313f).left) out.push_back(sample);
  }
  EXPECT_GT(Peak(out), 0.1f);
  EXPECT_LT(LargestStep(out), 0.03f);
}

TEST_F(SynthTest, NoTwoHitsAreAlikeButTheyRepeatFromSilence) {
  const auto first = Hit(0.1f);
  EXPECT_EQ(Hit(0.1f), first);
  Play(1.0f);
  synth.NoteOn(60, 1.0f);
  EXPECT_NE(Play(0.1f).left, first);
}

TEST_F(SynthTest, IsMonoUntilItIsWide) {
  for (Layer layer : {kNoise, kMetal, kBoom}) {
    Alone(layer);
    patch.width = 0.0f;
    synth.Silence();
    synth.NoteOn(60, 1.0f);
    const auto mono = Play(0.1f);
    EXPECT_EQ(mono.left, mono.right) << layer;
    patch.width = 1.0f;
    synth.Silence();
    synth.NoteOn(60, 1.0f);
    const auto wide = Play(0.1f);
    // A boom stays in the middle, for the speakers not to fight over it.
    EXPECT_EQ(wide.left == wide.right, layer == kBoom) << layer;
    EXPECT_NEAR(Rms(wide.left), Rms(wide.right), 0.3f * Rms(wide.left)) << layer;
    EXPECT_NEAR(20.0f * std::log10(Rms(wide.left) / Rms(mono.left)), 0.0f, 3.0f) << layer;
  }
}

TEST_F(SynthTest, SoftHitsAreSofterByAsMuchAsVelocitySays) {
  patch.velocity = 0.0f;
  EXPECT_GT(Peak(Hit(0.1f, 60, 0.1f)), 0.05f);
  EXPECT_EQ(Hit(0.1f, 60, 0.1f), Hit(0.1f, 60, 1.0f));
  patch.velocity = 1.0f;
  EXPECT_NEAR(Rms(Hit(0.1f, 60, 0.25f)), 0.25f * Rms(Hit(0.1f)), 0.02f);
}

TEST_F(SynthTest, TheBoomFallsToItsPitch) {
  Alone(kBoom);
  patch.contours[kBoom] = {.hold_s = 1.0f, .decay_s = 0.1f};
  patch.boom_hz = 80.0f;
  patch.drop_semitones = 36.0f;
  patch.drop_s = 0.2f;
  const auto cycles = [](const std::vector<float>& out) {
    int count = 0;
    for (size_t i = 1; i < out.size(); ++i) count += out[i - 1] < 0.0f && out[i] >= 0.0f;
    return count;
  };
  const auto out = Hit(0.8f);
  EXPECT_NEAR(cycles(Part(out, 0.3f, 0.8f)), 40, 1);
  EXPECT_GT(cycles(Part(out, 0.0f, 0.1f)), 16);
}

TEST_F(SynthTest, EveryKeyIsTheSameUntilItTracks) {
  Alone(kMetal);
  const auto middle = Hit(0.2f);
  EXPECT_EQ(Hit(0.2f, 72), middle);
  patch.key_track = 1.0f;
  patch.contours[kMetal] = {.hold_s = 1.0f};
  EXPECT_GT(Tone(Hit(1.0f, 72), 2.0f * 205.3f, kRate), 0.05f);
  EXPECT_LT(Tone(Hit(1.0f, 72), 205.3f, kRate), 0.01f);
}

// As the 909's cymbals do, which are recordings.
TEST_F(SynthTest, TuneMovesPitchesAndFiltersTogether) {
  Alone(kNoise);
  patch.contours[kNoise] = {.hold_s = 2.0f};
  patch.filters[kNoise] = {audio::FilterType::kBandPass, audio::FilterSlope::k24, 1000.0f, 0.9f};
  const auto balance = [&] {  // How much is at 2 kHz, against 1 kHz.
    const auto out = Hit(1.0f);
    float low = 0.0f, high = 0.0f;
    for (float cents : {-0.03f, -0.02f, -0.01f, 0.0f, 0.01f, 0.02f, 0.03f}) {
      low += Tone(out, 1000.0f * (1.0f + cents), kRate);
      high += Tone(out, 2000.0f * (1.0f + cents), kRate);
    }
    return high / low;
  };
  EXPECT_LT(balance(), 0.3f);
  patch.tune_semitones = 12.0f;
  EXPECT_GT(balance(), 3.0f);
}

TEST_F(SynthTest, TheShellRingsOnAfterWhateverStruckIt) {
  Alone(kNoise);
  patch.contours[kNoise] = {.decay_s = 0.01f};
  EXPECT_EQ(Peak(Part(Hit(0.5f), 0.1f, 0.5f)), 0.0f);
  patch.shell_mix = 1.0f;
  patch.shell_hz = 300.0f;
  patch.ring_s = 1.0f;
  const auto out = Hit(2.5f);
  EXPECT_GT(Tone(Part(out, 0.1f, 0.5f), 300.0f, kRate), 0.004f);
  EXPECT_EQ(Peak(Part(out, 2.0f, 2.5f)), 0.0f);
  EXPECT_EQ(synth.sounding(), 0u);
}

// A real crash gets brighter for a while after it is struck, which the 808's can't.
TEST_F(SynthTest, TheEnvelopeCanBrightenAHitAsItGoes) {
  Alone(kMetal);
  patch.contours[kMetal] = {.hold_s = 0.5f, .decay_s = 0.5f};
  patch.filters[kMetal].cutoff_hz = 1000.0f;
  patch.spare = {.attack_s = 0.3f, .decay_s = 0.4f};
  patch.by_envelope.metal_cutoff_octaves = 4.0f;
  const auto out = Hit(1.0f);
  const float struck = Brightness(Part(out, 0.0f, 0.05f));
  const float later = Brightness(Part(out, 0.28f, 0.33f));
  const float last = Brightness(Part(out, 0.8f, 0.9f));
  EXPECT_GT(later, 1.5f * struck);
  EXPECT_GT(later, 1.5f * last);
}

TEST_F(SynthTest, AnLfoCanMakeEveryHitDifferent) {
  Alone(kMetal);
  patch.by_lfo.level_db = 12.0f;
  patch.swing = {.hz = 0.1f, .shape = audio::LfoShape::kRandom, .run = audio::LfoRun::kOnce};
  std::vector<float> levels;
  for (int i = 0; i < 6; ++i) {
    synth.NoteOn(60, 1.0f);
    levels.push_back(Rms(Play(0.05f).left));
    Play(0.5f);
  }
  std::ranges::sort(levels);
  for (size_t i = 1; i < levels.size(); ++i) EXPECT_GT(levels[i], 1.01f * levels[i - 1]) << i;
}

TEST_F(SynthTest, EverySourceMovesEveryControl) {
  // Something of everything, at settings with room on both sides.
  patch.levels = {0.5f, 0.5f, 0.5f};
  patch.grain_hz = 2000.0f;
  for (auto& filter : patch.filters)
    filter = {audio::FilterType::kLowPass, audio::FilterSlope::k12, 2000.0f, 0.3f};
  patch.shell_mix = 0.4f;
  patch.drive_db = 6.0f;
  patch.width = 0.4f;
  patch.level = 0.3f;
  const auto played = [&] {
    synth.Silence();
    synth.NoteOn(60, 0.7f);
    return Play(0.1f).left;
  };
  const auto plain = played();
  for (const Source& source : kSources) {
    for (const Route& route : kRoutes) {
      const Patch before = patch;
      patch.*source.depths.*route.depth = route.starts[source.index];
      EXPECT_NE(played(), plain) << source.name << " to " << route.name;
      patch = before;
    }
  }
}

TEST_F(SynthTest, DriveAddsHarmonicsAndNoneAtNothing) {
  Alone(kBoom);
  patch.drop_semitones = 0.0f;
  patch.boom_hz = 100.0f;
  patch.contours[kBoom] = {.hold_s = 2.0f};
  const auto third = [&] {
    const auto out = Hit(1.0f);
    return Tone(out, 300.0f, kRate) / Tone(out, 100.0f, kRate);
  };
  EXPECT_LT(third(), 0.03f);
  patch.drive_db = 24.0f;
  EXPECT_GT(third(), 0.15f);
}

TEST_F(SynthTest, LengthIsOfWhatIsHeard) {
  patch.contours[kNoise].decay_s = 0.2f;
  patch.contours[kMetal].decay_s = 0.3f;
  patch.contours[kBoom].decay_s = 5.0f;
  EXPECT_NEAR(Length(patch), 0.3f, 0.001f);
  patch.by_velocity.boom_level = 0.5f;  // Now that might be.
  EXPECT_NEAR(Length(patch), 5.0f, 0.001f);
  patch.by_velocity.boom_level = 0.0f;
  patch.shell_mix = 0.1f;
  patch.ring_s = 2.0f;
  EXPECT_NEAR(Length(patch), 2.3f, 0.001f);
}

TEST_F(SynthTest, AFlurryOfEverythingStaysInRange) {
  patch.levels = {1.0f, 1.0f, 1.0f};
  patch.level = 1.0f;
  patch.shell_mix = 0.5f;
  patch.drive_db = kDeepestDrive;
  patch.width = 1.0f;
  float most = 0.0f;
  for (int i = 0; i < 40; ++i) {
    synth.NoteOn(30 + i, 1.0f);
    const auto [left, right] = Play(0.02f);
    ASSERT_LE(Peak(left), 1.0f);
    ASSERT_LE(Peak(right), 1.0f);
    most = std::max(most, Peak(left));
  }
  EXPECT_GT(most, 0.7f);
}

}  // namespace
}  // namespace trucks
