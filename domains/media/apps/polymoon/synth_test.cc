#include "domains/media/apps/polymoon/synth.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <random>
#include <vector>

#include "domains/media/libs/audio/testing/signal.h"

namespace polymoon {
namespace {

using audio::testing::LargestStep;
using audio::testing::Peak;

constexpr float kRate = 48000.0f;

float Hz(float note) { return 440.0f * std::exp2((note - 69.0f) / 12.0f); }

// One bare oscillator with the filter open, steady while a key is down, and quiet
// enough that eight of them add up without distorting.
Patch Plain() {
  Patch patch;
  patch.wave = patch.second_wave = Wave::kTriangle;
  patch.interval_semitones = patch.second_level = 0.0f;
  patch.cutoff_hz = 20000.0f;
  patch.resonance = patch.key_track = 0.0f;
  patch.lfo = patch.envelope = patch.second_envelope = {};
  patch.loudness = patch.second = {.attack_s = 0.001f, .sustain = 1.0f, .release_s = 0.02f};
  patch.level = 0.2f;
  patch.spread = 0.0f;
  patch.velocity = 1.0f;
  return patch;
}

class SynthTest : public ::testing::Test {
 protected:
  SynthTest() { synth.Prepare(kRate); }

  std::vector<float> Render(const Patch& patch, float seconds) {
    std::vector<float> out(static_cast<size_t>(seconds * kRate));
    for (float& sample : out) sample = synth.Next(patch).left;
    return out;
  }
  // How loud a note is in the next half second, on one side.
  float Loudness(const Patch& patch, float note, float Frame::*side = &Frame::left) {
    Synth copy = synth;  // Listening doesn't move it on.
    std::vector<float> out(static_cast<size_t>(kRate / 2));
    for (float& sample : out) sample = copy.Next(patch).*side;
    return audio::testing::Tone(out, Hz(note), kRate);
  }
  int Sounding() const { return std::popcount(synth.sounding()); }

  static constexpr float kAudible = 0.02f;
  static constexpr float kGone = 0.001f;
  Synth synth;
  const Patch plain = Plain();
};

TEST_F(SynthTest, SilentUntilANoteArrives) {
  EXPECT_EQ(Peak(Render(plain, 0.1f)), 0.0f);
  EXPECT_EQ(Sounding(), 0);
}

TEST_F(SynthTest, AChordSoundsEveryNoteAndReleasingOneLeavesTheRest) {
  for (int note : {60, 64, 67}) synth.NoteOn(note, 1.0f);
  Render(plain, 0.1f);
  for (float note : {60.0f, 64.0f, 67.0f}) EXPECT_GT(Loudness(plain, note), kAudible) << note;
  EXPECT_EQ(Sounding(), 3);
  const float third = Loudness(plain, 60);
  synth.NoteOff(64);
  Render(plain, 0.3f);
  EXPECT_LT(Loudness(plain, 64), kGone);
  EXPECT_NEAR(Loudness(plain, 60), third, 0.1f * third);
  EXPECT_GT(Loudness(plain, 67), kAudible);
  EXPECT_EQ(Sounding(), 2);
}

TEST_F(SynthTest, AVoiceIsFreeOnceItsReleaseEnds) {
  synth.NoteOn(60, 1.0f);
  Render(plain, 0.05f);
  synth.NoteOff(60);
  Render(plain, 0.005f);
  EXPECT_EQ(Sounding(), 1);
  Render(plain, 0.1f);
  EXPECT_EQ(Sounding(), 0);
}

TEST_F(SynthTest, OneNoteTooManyTakesOverTheOneHeldLongest) {
  for (int i = 0; i < Synth::kVoices; ++i) synth.NoteOn(50 + 3 * i, 1.0f);
  Render(plain, 0.1f);
  for (int i = 0; i < Synth::kVoices; ++i)
    EXPECT_GT(Loudness(plain, static_cast<float>(50 + 3 * i)), kAudible) << i;
  synth.NoteOn(81, 1.0f);
  Render(plain, 0.1f);
  EXPECT_EQ(Sounding(), Synth::kVoices);
  EXPECT_LT(Loudness(plain, 50), kGone);
  for (int note : {53, 71, 81})
    EXPECT_GT(Loudness(plain, static_cast<float>(note)), kAudible) << note;
  // Its key coming up later stops nothing.
  synth.NoteOff(50);
  Render(plain, 0.1f);
  EXPECT_EQ(Sounding(), Synth::kVoices);
}

TEST_F(SynthTest, AReleasedVoiceIsTakenBeforeAHeldOneAndTheEarliestReleasedFirst) {
  Patch slow = plain;
  slow.loudness.release_s = 5.0f;
  for (int i = 0; i < Synth::kVoices; ++i) synth.NoteOn(50 + 3 * i, 1.0f);
  Render(slow, 0.1f);
  synth.NoteOff(62);
  Render(slow, 0.01f);
  synth.NoteOff(56);
  synth.NoteOn(81, 1.0f);
  Render(slow, 0.1f);
  EXPECT_LT(Loudness(slow, 62), kGone);
  for (int note : {50, 53, 56, 81})
    EXPECT_GT(Loudness(slow, static_cast<float>(note)), kAudible) << note;
}

TEST_F(SynthTest, ReleasingAllDoesNotPutTheRestAheadOfAnEarlierRelease) {
  Patch slow = plain;
  slow.loudness.release_s = 5.0f;
  for (int i = 0; i < Synth::kVoices; ++i) synth.NoteOn(50 + 3 * i, 1.0f);
  Render(slow, 0.1f);
  synth.NoteOff(71);
  Render(slow, 0.01f);
  synth.ReleaseAll();
  synth.NoteOn(81, 1.0f);
  Render(slow, 0.1f);
  EXPECT_LT(Loudness(slow, 71), kGone);
  for (int note : {50, 53, 68, 81})
    EXPECT_GT(Loudness(slow, static_cast<float>(note)), 5 * kGone) << note;
}

TEST_F(SynthTest, TakingOverAVoiceDoesNotClick) {
  Patch patch = plain;
  patch.cutoff_hz = 400.0f;
  for (int after = 0; after < 20; ++after) {  // Wherever it is in its cycle.
    synth.Prepare(kRate);
    synth.NoteOn(36, 1.0f);  // The one to be taken, so loud that the rest hardly count.
    for (int i = 1; i < Synth::kVoices; ++i) synth.NoteOn(36 + i, 0.01f);
    auto out = Render(patch, 0.2f + 0.001f * static_cast<float>(after));
    const float before = LargestStep(out);
    out = {out.back()};
    synth.NoteOn(47, after % 2 == 0 ? 0.1f : 1.0f);
    for (float sample : Render(patch, 0.05f)) out.push_back(sample);
    EXPECT_LT(LargestStep(out), 2.5f * before) << after;  // It is almost twice as high.
  }
}

// A free voice keeps nothing from the note it last played.
TEST_F(SynthTest, EveryNoteStartsTheSame) {
  Patch patch = plain;
  patch.wave = Wave::kPulse;  // Lopsided, for the drive to lean on.
  patch.pulse_width = 0.95f;
  patch.unison = 3;
  patch.drive_db = 24.0f;
  patch.second.attack_s = 0.5f;
  patch.second.release_s = 5.0f;
  patch.second_envelope.cutoff_octaves = -4.0f;
  Patch other = patch;
  other.cutoff_hz = 200.0f;
  other.level = 0.5f;
  synth.NoteOn(60, 1.0f);
  const auto first = Render(patch, 0.3f);
  synth.NoteOff(60);
  Render(patch, 0.1f);
  synth.NoteOn(50, 0.1f);
  Render(other, 0.6f);
  synth.NoteOff(50);
  Render(other, 0.1f);
  ASSERT_EQ(Sounding(), 0);
  Render(patch, 0.001f);
  synth.NoteOn(60, 1.0f);
  EXPECT_EQ(Render(patch, 0.3f), first);
}

TEST_F(SynthTest, TheSecondEnvelopeReleasesWithTheKey) {
  Patch patch = plain;
  patch.loudness.release_s = 5.0f;
  patch.second_envelope.tune_semitones = 12.0f;
  synth.NoteOn(60, 1.0f);
  Render(patch, 0.1f);
  EXPECT_GT(Loudness(patch, 72), kAudible);
  synth.NoteOff(60);
  Render(patch, 0.1f);
  EXPECT_GT(Loudness(patch, 60), kAudible);
}

TEST_F(SynthTest, AskingForTheSameNoteAgainUsesItsOwnVoice) {
  for (int i = 0; i < 3; ++i) {
    synth.NoteOn(60, 1.0f);
    Render(plain, 0.01f);
    synth.NoteOff(60);
    synth.NoteOn(60, 1.0f);
    Render(plain, 0.01f);
  }
  EXPECT_EQ(Sounding(), 1);
}

class RetriggerTest : public SynthTest {
 protected:
  RetriggerTest() {
    patch.wave = patch.second_wave = Wave::kSaw;
    patch.interval_semitones = 0.1f;
    patch.second_level = 0.7f;
    patch.noise_level = 0.5f;
    patch.unison = 3;
    patch.cutoff_hz = 300.0f;
    patch.resonance = 0.5f;
    patch.drive_db = 12.0f;
    patch.second_envelope.cutoff_octaves = 3.0f;
    patch.second.sustain = 0.0f;
    patch.loudness.release_s = 0.5f;
  }
  std::vector<float> Strike(bool retrigger = true, float velocity = 1.0f) {
    synth.NoteOn(45, velocity, retrigger);
    return Render(patch, 0.05f);
  }

  static constexpr size_t kGone = 100;  // Just over 2 ms.
  Patch patch = plain;
};

TEST_F(RetriggerTest, AKeyStruckAgainStartsAsIfFromSilence) {
  const auto first = Strike();
  for (bool on : {true, false}) {
    for (float gap : {0.0f, 0.003f, 0.1f}) {
      synth.Silence();
      Render(patch, 0.01f);
      synth.NoteOn(45, 0.5f);  // Softer, so that its loudness could linger too.
      Render(patch, 0.0637f);
      synth.NoteOff(45);
      Render(patch, gap);
      const auto again = Strike(on);
      float apart = 0.0f;
      for (size_t i = kGone; i < first.size(); ++i)
        apart = std::max(apart, std::abs(again[i] - first[i]));
      if (on) {
        EXPECT_EQ(apart, 0.0f) << gap;
      } else {
        EXPECT_GT(apart, 0.02f) << gap;
      }
    }
  }
}

TEST_F(RetriggerTest, ANoteThatTakesOverAVoiceStartsAsIfFromSilenceAtAnyRate) {
  for (float rate : {44100.0f, 48000.0f, 96000.0f}) {
    const auto play = [&] {
      std::vector<Frame> out(static_cast<size_t>(0.05f * rate));
      for (Frame& frame : out) frame = synth.Next(patch);
      return out;
    };
    synth.Prepare(rate);
    synth.NoteOn(45, 1.0f);
    const auto first = play();
    for (bool on : {true, false}) {
      synth.Silence();
      synth.NoteOn(57, 0.5f);  // Held longest, and all there is to hear.
      for (int i = 1; i < Synth::kVoices; ++i) synth.NoteOn(60 + i, 0.0f);
      play();
      ASSERT_EQ(Sounding(), Synth::kVoices);
      synth.NoteOn(45, 1.0f, on);
      const auto again = play();
      ASSERT_EQ(Sounding(), Synth::kVoices);
      float apart = 0.0f;
      for (size_t i = static_cast<size_t>(0.0021f * rate); i < first.size(); ++i)
        apart = std::max({apart, std::abs(again[i].left - first[i].left),
                          std::abs(again[i].right - first[i].right)});
      if (on) {
        EXPECT_EQ(apart, 0.0f) << rate;
      } else {
        EXPECT_GT(apart, 0.02f) << rate;
      }
    }
  }
}

TEST_F(RetriggerTest, AnAccentIsTheSameAfterAnyStrike) {
  patch.by_velocity.cutoff_octaves = 3.0f;
  patch.by_wheel.resonance = 0.5f;
  synth.Wheel(0.6f);
  const auto first = Strike();
  synth.NoteOn(45, 0.2f, true);
  Render(patch, 0.0637f);
  const auto again = Strike();
  for (size_t i = kGone; i < first.size(); ++i) ASSERT_EQ(again[i], first[i]) << i;
}

TEST_F(RetriggerTest, CuttingANoteShortDoesNotClick) {
  patch = plain;  // Dull, so that a click would stand out.
  patch.loudness.attack_s = 0.01f;
  auto out = Strike();
  const float usual = LargestStep(out);
  for (int i = 0; i < 40; ++i) {
    synth.NoteOn(45, 1.0f, true);
    const auto more = Render(patch, 0.0213f);
    out.insert(out.end(), more.begin(), more.end());
  }
  EXPECT_LT(LargestStep(out), usual + 0.005f);
}

TEST_F(RetriggerTest, ANoteTooShortToSoundStillLetsTheLastOneFade) {
  patch = plain;
  patch.level = 1.0f;
  for (size_t held : {0, 48}) {
    synth.Silence();
    patch.loudness.attack_s = 0.001f;
    auto out = Strike();
    // Cut it off where it is loud, which it is somewhere in each cycle.
    for (int i = 0; i < 1000 && std::abs(out.back()) < 0.1f; ++i)
      out.push_back(synth.Next(patch).left);
    ASSERT_GE(std::abs(out.back()), 0.1f);
    patch.loudness.attack_s = 3.0f;  // So slow that the short note is still silent when let go.
    synth.NoteOn(45, 1.0f, true);
    std::vector<float> tail{out.back()};
    for (size_t i = 0; i < kGone; ++i) {
      if (i == held) synth.NoteOff(45);
      tail.push_back(synth.Next(patch).left);
    }
    EXPECT_LT(LargestStep(tail), 0.01f) << held;
    EXPECT_NEAR(tail[1 + 48], tail[0] / 2.0f, 0.02f) << held;  // After 1 of its 2 ms.
    EXPECT_LT(std::abs(tail.back()), 1e-3f) << held;
    Render(patch, 0.05f);
    EXPECT_EQ(Sounding(), 0) << held;
  }
}

TEST_F(RetriggerTest, TheFadeIsOnBothSidesHoweverManyStrikesCutIt) {
  patch.level = 1.0f;
  patch.stereo = 0.8f;  // With an oscillator to either side, neither is like the other.
  Strike();
  patch.loudness.attack_s = 3.0f;  // So the next is silent, and all there is to hear is the fade.
  Frame before = synth.Next(patch);
  const auto lopsided = [&] {
    return std::abs(before.left) >= 0.1f && std::abs(before.right) >= 0.1f &&
           std::abs(before.left - before.right) >= 0.05f;
  };
  for (int i = 0; i < 1000 && !lopsided(); ++i) before = synth.Next(patch);
  ASSERT_TRUE(lopsided());
  for (int i = 0; i < 2; ++i) synth.NoteOn(45, 1.0f, true);  // Both in one sample.
  const Frame after = synth.Next(patch);
  EXPECT_NEAR(after.left, before.left, 0.01f);
  EXPECT_NEAR(after.right, before.right, 0.01f);
}

TEST_F(RetriggerTest, SilenceCutsTheFadeToo) {
  patch.level = 1.0f;
  for (bool fading : {true, false}) {
    auto out = Strike();
    for (int i = 0; i < 1000 && std::abs(out.back()) < 0.1f; ++i)
      out.push_back(synth.Next(patch).left);
    ASSERT_GE(std::abs(out.back()), 0.1f);
    if (fading) synth.NoteOn(45, 1.0f, true);
    synth.Silence();
    EXPECT_EQ(synth.Next(patch).left, 0.0f);
    // Nor does it come back under the next, even one cut short by another.
    for (int i = 0; i < 2; ++i) synth.NoteOn(45, 1.0f, true);
    EXPECT_LT(std::abs(synth.Next(patch).left), 0.01f) << fading;
  }
}

TEST_F(SynthTest, EachNoteHasEnvelopesOfItsOwn) {
  Patch pluck = plain;
  pluck.loudness.decay_s = 0.1f;
  pluck.loudness.sustain = 0.0f;
  synth.NoteOn(60, 1.0f);
  Render(pluck, 0.5f);
  synth.NoteOn(72, 1.0f);
  const auto struck = Render(pluck, 0.03f);
  EXPECT_GT(Peak(struck), kAudible);
  EXPECT_LT(audio::testing::Tone(struck, Hz(60), kRate), 0.1f * Peak(struck));

  // The second, on the interval: it has settled for one note when the next starts.
  synth.Silence();
  Patch bend = plain;
  bend.second = {.attack_s = 0.001f, .decay_s = 1.0f, .sustain = 0.0f, .release_s = 0.02f};
  bend.second_envelope.tune_semitones = 12.0f;
  synth.NoteOn(48, 1.0f);
  Render(bend, 1.2f);
  const float settled = Loudness(bend, 48);
  synth.NoteOn(67, 1.0f);
  EXPECT_NEAR(Loudness(bend, 48), settled, 0.1f * settled);
  EXPECT_LT(Loudness(bend, 67), 0.8f * settled);  // Still on its way down.
}

TEST_F(SynthTest, EveryNoteFollowsTheOneLfo) {
  Patch patch = plain;
  patch.lfo_shape = LfoShape::kSquare;
  patch.lfo_hz = 0.5f;
  patch.lfo.tune_semitones = 12.0f;  // Up for a second, then down for one.
  synth.NoteOn(60, 1.0f);
  Render(patch, 0.6f);
  synth.NoteOn(65, 1.0f);
  EXPECT_GT(Loudness(patch, 77), kAudible / 2);
  Render(patch, 0.6f);
  EXPECT_GT(Loudness(patch, 48), kAudible);
  EXPECT_GT(Loudness(patch, 53), kAudible);
}

TEST_F(SynthTest, ANoteOnTheBeatSoundsTheSameOverAnother) {
  Patch patch = plain;
  patch.wave = Wave::kSaw;
  patch.cutoff_hz = 500.0f;
  patch.lfo.cutoff_octaves = 4.0f;
  patch.lfo_sync = 8;  // A quarter.
  for (auto shape : {audio::LfoShape::kTriangle, audio::LfoShape::kSquare, audio::LfoShape::kSawUp,
                     audio::LfoShape::kSawDown, audio::LfoShape::kRandom, audio::LfoShape::kSmooth,
                     audio::LfoShape::kPerlin, audio::LfoShape::kWalk, audio::LfoShape::kCoin}) {
    patch.lfo_shape = shape;
    const auto beat = [&](bool over_another) {
      synth = {};
      synth.Prepare(kRate);
      synth.Follow({.bpm = 120.0, .position = 0.5}, patch.lfo_sync);
      if (over_another) synth.NoteOn(72, 0.0f);  // Unheard.
      Render(patch, 0.25f);
      synth.Follow({.bpm = 120.0, .position = 1.0}, patch.lfo_sync);
      synth.NoteOn(36, 1.0f);
      return Render(patch, 0.1f);
    };
    const auto alone = beat(false);
    const auto over = beat(true);
    ASSERT_GT(Peak(alone), kAudible);
    for (size_t i = 0; i < alone.size(); ++i)
      ASSERT_NEAR(alone[i], over[i], 0.002f) << static_cast<int>(shape) << " " << i;
  }
}

TEST_F(SynthTest, TheSecondOscillatorPlaysAtItsIntervalAndLevel) {
  Patch patch = plain;
  patch.interval_semitones = 7.0f;
  synth.NoteOn(60, 1.0f);
  EXPECT_LT(Loudness(patch, 67), kGone);
  patch.second_level = 1.0f;
  Render(patch, 0.2f);
  EXPECT_NEAR(Loudness(patch, 67), Loudness(patch, 60), 0.1f * Loudness(patch, 60));
  patch.tune_semitones = 2.0f;  // Moves both.
  Render(patch, 0.2f);
  EXPECT_GT(Loudness(patch, 62), kAudible);
  EXPECT_GT(Loudness(patch, 69), kAudible);
}

TEST_F(SynthTest, TheFirstOscillatorCanBeTurnedDown) {
  Patch patch = plain;
  patch.interval_semitones = 7.0f;
  patch.second_level = 1.0f;
  patch.first_level = 0.0f;
  synth.NoteOn(60, 1.0f);
  EXPECT_LT(Loudness(patch, 60), kGone);
  EXPECT_GT(Loudness(patch, 67), kAudible);
}

class SpreadTest : public SynthTest {
 protected:
  // From -1, all on the left, to 1.
  float Side(const Patch& patch, float note) {
    const float left = Loudness(patch, note), right = Loudness(patch, note, &Frame::right);
    return (right - left) / (right + left);
  }
  static Patch Wide() {
    Patch patch = Plain();
    patch.spread = 1.0f;
    return patch;
  }
};

TEST_F(SpreadTest, WithoutItBothSidesAreTheSame) {
  for (int note : {48, 55, 64, 71}) synth.NoteOn(note, 1.0f);
  for (int i = 0; i < 1000; ++i) {
    const Frame frame = synth.Next(plain);
    ASSERT_EQ(frame.left, frame.right);
  }
}

TEST_F(SpreadTest, OneNoteStaysInTheMiddleAndAChordFansOut) {
  const Patch wide = Wide();
  synth.NoteOn(48, 1.0f);
  Render(wide, 0.1f);
  EXPECT_NEAR(Side(wide, 48), 0.0f, 0.01f);
  for (int i = 1; i < Synth::kVoices; ++i) synth.NoteOn(48 + 3 * i, 1.0f);
  Render(wide, 0.1f);
  std::vector<float> sides;
  for (int i = 0; i < Synth::kVoices; ++i)
    sides.push_back(Side(wide, static_cast<float>(48 + 3 * i)));
  float sum = 0.0f;
  for (float side : sides) sum += side;
  EXPECT_NEAR(sum / Synth::kVoices, 0.0f, 0.15f);  // Neither side is heavy.
  EXPECT_LT(sides[1] * sides[2], 0.0f);            // Even three notes go both ways.
  std::ranges::sort(sides);
  EXPECT_LT(sides.front(), -0.9f);
  EXPECT_GT(sides.back(), 0.9f);
  for (size_t i = 1; i < sides.size(); ++i) EXPECT_GT(sides[i] - sides[i - 1], 0.05f) << i;
}

TEST_F(SpreadTest, ANoteKeepsItsPlaceWhenTheOthersEnd) {
  const Patch wide = Wide();
  for (int note : {48, 55}) synth.NoteOn(note, 1.0f);
  Render(wide, 0.1f);
  const float side = Side(wide, 55);
  EXPECT_GT(std::abs(side), 0.1f);
  synth.NoteOff(48);
  Render(wide, 0.5f);
  EXPECT_EQ(Sounding(), 1);
  EXPECT_NEAR(Side(wide, 55), side, 0.02f);
  synth.NoteOff(55);
  Render(wide, 0.5f);
  synth.NoteOn(55, 1.0f);  // With no other key down, it's in the middle.
  Render(wide, 0.1f);
  EXPECT_NEAR(Side(wide, 55), 0.0f, 0.01f);
}

TEST_F(SpreadTest, AMelodyStaysInTheMiddleWhileEarlierNotesRing) {
  Patch wide = Wide();
  wide.loudness.release_s = 5.0f;
  for (int note : {48, 55, 62, 69}) {
    synth.NoteOn(note, 1.0f);
    Render(wide, 0.1f);
    EXPECT_NEAR(Side(wide, static_cast<float>(note)), 0.0f, 0.01f) << note;
    synth.NoteOff(note);
  }
  EXPECT_EQ(Sounding(), 4);
}

TEST_F(SpreadTest, ANewNoteTakesThePlaceThatAHeldOneLeft) {
  const Patch wide = Wide();
  for (int note : {48, 55, 62}) synth.NoteOn(note, 1.0f);
  Render(wide, 0.1f);
  const float left = Side(wide, 55), right = Side(wide, 62);
  synth.NoteOff(55);
  synth.NoteOn(69, 1.0f);
  Render(wide, 0.1f);
  EXPECT_NEAR(Side(wide, 69), left, 0.02f);
  EXPECT_NEAR(Side(wide, 62), right, 0.02f);
  EXPECT_NEAR(Side(wide, 48), 0.0f, 0.02f);
}

TEST_F(SpreadTest, ANoteStartsInItsPlace) {
  const Patch wide = Wide();
  synth.NoteOn(48, 0.0f);  // In the middle, unheard.
  synth.NoteOn(55, 1.0f);
  const float side = Side(wide, 55);
  float left = 0.0f, right = 0.0f;
  for (int i = 0; i < 48; ++i) {
    const Frame frame = synth.Next(wide);
    left += std::abs(frame.left);
    right += std::abs(frame.right);
  }
  EXPECT_GT(left, 0.0f);
  EXPECT_NEAR((right - left) / (right + left), side, 0.03f);
}

TEST_F(SpreadTest, MovingARingingNoteDoesNotClick) {
  Patch wide = Wide();
  wide.loudness.release_s = 5.0f;
  for (int after = 0; after < 20; ++after) {  // Wherever it is in its cycle.
    synth.Prepare(kRate);
    synth.NoteOn(30, 0.01f);
    synth.NoteOn(36, 1.0f);
    auto out = Render(wide, 0.2f + 0.001f * static_cast<float>(after));
    const float side = Side(wide, 36);
    const float before = LargestStep(out);
    out = {out.back()};
    synth.NoteOff(30);
    synth.NoteOff(36);
    synth.NoteOn(36, 1.0f);
    for (float sample : Render(wide, 0.1f)) out.push_back(sample);
    EXPECT_LT(LargestStep(out), 1.5f * before) << after;
    EXPECT_GT(std::abs(Side(wide, 36) - side), 0.1f);
  }
}

TEST_F(SpreadTest, HalfOfItGoesPartOfTheWay) {
  Patch half = Wide();
  for (int note : {48, 55}) synth.NoteOn(note, 1.0f);
  Render(half, 0.1f);
  const float all = std::abs(Side(half, 55));
  half.spread = 0.3f;
  Render(half, 0.1f);
  EXPECT_LT(std::abs(Side(half, 55)), 0.6f * all);
  EXPECT_GT(std::abs(Side(half, 55)), 0.1f * all);
}

TEST_F(SpreadTest, ItMakesNothingLouder) {
  const auto power = [&](const Patch& patch) {
    return std::hypot(Loudness(patch, 55), Loudness(patch, 55, &Frame::right));
  };
  for (int note : {48, 55}) synth.NoteOn(note, 1.0f);
  Render(plain, 0.1f);
  const float before = power(plain);
  Render(Wide(), 0.1f);
  EXPECT_NEAR(power(Wide()), before, 0.02f * before);
}

TEST_F(SpreadTest, EachNoteMovesItsOwn) {
  Patch patch = Plain();
  patch.second = {.attack_s = 0.001f, .decay_s = 1.0f, .sustain = 0.0f, .release_s = 0.02f};
  patch.second_envelope.spread = 1.0f;
  for (int note : {48, 55}) synth.NoteOn(note, 1.0f);
  Render(patch, 1.5f);  // Those have settled in the middle when the next starts.
  synth.NoteOn(64, 1.0f);
  EXPECT_NEAR(Side(patch, 55), 0.0f, 0.02f);
  EXPECT_GT(std::abs(Side(patch, 64)), 0.05f);
}

class StereoTest : public SpreadTest {
 protected:
  // A fifth between the oscillators, to tell them by, and too quiet to distort.
  static Patch Fifth(float stereo) {
    Patch patch = Plain();
    patch.interval_semitones = 7.0f;
    patch.first_level = patch.second_level = 0.1f;
    patch.level = 1.0f;
    patch.stereo = stereo;
    return patch;
  }
};

TEST_F(StereoTest, ItMovesTheOscillatorsOfOneNoteApart) {
  synth.NoteOn(60, 1.0f);
  Render(Fifth(0.0f), 0.1f);
  EXPECT_NEAR(Side(Fifth(0.0f), 60), 0.0f, 0.001f);
  EXPECT_NEAR(Side(Fifth(0.0f), 67), 0.0f, 0.001f);
  Render(Fifth(0.4f), 0.2f);
  EXPECT_NEAR(Side(Fifth(0.4f), 60), -0.21f, 0.02f);
  EXPECT_NEAR(Side(Fifth(0.4f), 67), 0.21f, 0.02f);
  Render(Fifth(1.0f), 0.2f);
  EXPECT_LT(Side(Fifth(1.0f), 60), -0.95f);
  EXPECT_GT(Side(Fifth(1.0f), 67), 0.95f);
}

TEST_F(StereoTest, ItMakesNothingLouder) {
  const auto power = [&](const Patch& patch, float note) {
    return std::hypot(Loudness(patch, note), Loudness(patch, note, &Frame::right));
  };
  synth.NoteOn(60, 1.0f);
  Render(Fifth(0.0f), 0.1f);
  for (float note : {60.0f, 67.0f}) {
    Synth before = synth;
    const float middle = power(Fifth(0.0f), note);
    Render(Fifth(1.0f), 0.2f);
    EXPECT_NEAR(power(Fifth(1.0f), note), middle, 0.03f * middle) << note;
    synth = before;
  }
}

TEST_F(StereoTest, UnisonMakesTwoOscillatorsInTuneWide) {
  Patch patch = Fifth(1.0f);
  patch.wave = patch.second_wave = Wave::kSaw;
  patch.interval_semitones = 0.0f;
  // How much the sides differ, against how loud they are.
  const auto width = [&] {
    synth.Silence();
    synth.NoteOn(60, 1.0f);
    float apart = 0.0f, all = 0.0f;
    for (int i = 0; i < static_cast<int>(kRate); ++i) {
      const auto [left, right] = synth.Next(patch);
      apart += (left - right) * (left - right) / 2.0f;
      all += (left * left + right * right) / 2.0f;
    }
    return apart / all;
  };
  EXPECT_LT(width(), 1e-3f);
  patch.unison = 5;
  EXPECT_GT(width(), 0.4f);
  patch.stereo = 0.0f;
  EXPECT_LT(width(), 1e-3f);
}

class NoiseTest : public SynthTest {
 protected:
  // With both oscillators down, and quiet enough not to distort.
  NoiseTest() {
    patch.first_level = patch.second_level = 0.0f;
    patch.noise_level = 0.1f;
    patch.level = 1.0f;
  }
  struct Sides {
    float left = 0.0f, right = 0.0f, apart = 0.0f;
  };
  // How loud these notes are together, and how much the sides differ.
  Sides Hear(std::initializer_list<int> notes) {
    synth.Prepare(rate);
    for (int note : notes) synth.NoteOn(note, 1.0f);
    Render(patch, 0.1f);
    Sides sides;
    constexpr int kSamples = 48000;
    for (int i = 0; i < kSamples; ++i) {
      const auto [left, right] = synth.Next(patch);
      sides.left += left * left / kSamples;
      sides.right += right * right / kSamples;
      sides.apart += (left - right) * (left - right) / kSamples;
    }
    return {std::sqrt(sides.left), std::sqrt(sides.right), std::sqrt(sides.apart)};
  }

  float rate = kRate;
  Patch patch = plain;
};

TEST_F(NoiseTest, ItIsAsLoudAsOneOscillator) {
  const auto noise = Hear({60});
  patch.noise_level = 0.0f;
  EXPECT_EQ(Hear({60}).left, 0.0f);
  patch.wave = Wave::kSaw;
  patch.first_level = 0.1f;
  const auto saw = Hear({60});
  EXPECT_NEAR(noise.left, saw.left, 0.2f * saw.left);
  EXPECT_NEAR(noise.right, saw.right, 0.2f * saw.right);
}

TEST_F(NoiseTest, TheFilterShapesIt) {
  const float open = Hear({60}).left;
  patch.cutoff_hz = 500.0f;
  EXPECT_LT(Hear({60}).left, 0.3f * open);
}

TEST_F(NoiseTest, StereoMakesItWideAndNoLouder) {
  const auto middle = Hear({60});
  EXPECT_GT(middle.left, 0.001f);
  EXPECT_LT(middle.apart, 1e-6f);
  patch.stereo = 1.0f;
  const auto wide = Hear({60});
  EXPECT_NEAR(wide.apart, std::hypot(wide.left, wide.right), 0.05f * wide.left);
  EXPECT_NEAR(std::hypot(wide.left, wide.right), std::hypot(middle.left, middle.right),
              0.05f * middle.left);
}

// The same noise twice is twice as loud, and hollow if it is a little late.
TEST_F(NoiseTest, TheNotesOfAChordShareNone) {
  const float one = Hear({60}).left;
  EXPECT_GT(one, 0.001f);
  EXPECT_NEAR(Hear({60, 61}).left, std::sqrt(2.0f) * one, 0.05f * one);
  EXPECT_NEAR(Hear({48, 55, 64, 71}).left, 2.0f * one, 0.1f * one);
}

// A host can change the rate of one that is already playing.
TEST_F(NoiseTest, ItIsAsLoudAtAnySampleRate) {
  patch.cutoff_hz = 2000.0f;
  const float usual = Hear({60}).left;
  ASSERT_GT(usual, 0.001f);
  for (float each : {44100.0f, 96000.0f, 192000.0f, kRate}) {
    rate = each;
    EXPECT_NEAR(Hear({60}).left, usual, 0.1f * usual) << rate;
  }
}

TEST_F(SynthTest, UnisonSpreadsBothOscillators) {
  Patch patch = plain;
  patch.interval_semitones = 7.0f;
  patch.second_level = 1.0f;
  patch.unison = 3;
  patch.detune_cents = 50.0f;
  synth.NoteOn(60, 1.0f);
  Render(patch, 0.1f);
  for (float note : {60.0f, 67.0f})
    for (float side : {-0.5f, 0.5f}) EXPECT_GT(Loudness(patch, note + side), kAudible) << note;
  patch.detune_cents = 5.0f;  // Turned while the note sounds.
  Render(patch, 0.1f);
  for (float note : {60.0f, 67.0f})
    for (float side : {-0.5f, 0.5f}) EXPECT_LT(Loudness(patch, note + side), kGone) << note;
}

TEST_F(StereoTest, DistortingDoesNotNarrowIt) {
  Patch patch = Fifth(1.0f);
  patch.first_level = 1.0f;
  patch.cutoff_hz = Hz(60);  // The first oscillator peaks far beyond the limit.
  patch.resonance = 1.0f;
  synth.NoteOn(60, 1.0f);
  Render(patch, 0.3f);
  EXPECT_LT(Side(patch, 60), -0.95f);
  EXPECT_LT(Peak(Render(patch, 0.1f)), 0.6f);
}

TEST_F(StereoTest, DrivingDoesNotNarrowItEither) {
  Patch patch = Fifth(1.0f);
  patch.drive_db = 24.0f;
  synth.NoteOn(60, 1.0f);
  Render(patch, 0.3f);
  EXPECT_LT(Side(patch, 60), -0.95f);
  EXPECT_GT(Side(patch, 67), 0.95f);
}

TEST_F(StereoTest, OscillatorsOutOfStepAreHeldBackToo) {
  Patch patch = Fifth(1.0f);
  patch.first_level = patch.second_level = 1.0f;
  patch.interval_semitones = 0.1f;  // They cancel out in mono after a third of a second.
  patch.cutoff_hz = Hz(60);
  patch.resonance = 1.0f;
  synth.NoteOn(60, 1.0f);
  EXPECT_LT(Peak(Render(patch, 1.0f)), 0.6f);
}

TEST_F(StereoTest, ANoteOffToOneSideIsHeldBackAsMuch) {
  Patch patch = Fifth(0.0f);
  patch.first_level = patch.second_level = 1.0f;
  patch.interval_semitones = 1.0f;  // They cancel out after 30 ms.
  patch.cutoff_hz = Hz(60);
  patch.resonance = 1.0f;
  patch.drive_db = 24.0f;
  for (int note : {40, 45, 50}) synth.NoteOn(note, 0.0f);  // Unheard.
  synth.NoteOn(60, 1.0f);                                  // At the edge.
  const Synth struck = synth;
  for (float spread : {-1.0f, 0.5f, 1.0f}) {
    for (float stereo : {0.01f, 0.3f, 1.0f}) {
      synth = struck;
      patch.spread = spread;
      patch.stereo = stereo;
      float most = 0.0f;
      for (int i = 0; i < 4800; ++i) {
        const Frame frame = synth.Next(patch);
        most = std::max(most, std::hypot(frame.left, frame.right));
      }
      // As loud as one full note in the middle, on both sides together.
      EXPECT_LT(most, 0.58f) << spread << " " << stereo;
    }
  }
}

TEST_F(StereoTest, ANoteAtTheEdgeOfAChordLosesNeitherOscillator) {
  Patch patch = Fifth(1.0f);
  patch.spread = 1.0f;
  for (int note : {40, 45, 50}) synth.NoteOn(note, 0.0f);  // Unheard.
  synth.NoteOn(60, 1.0f);                                  // All the way left.
  Render(patch, 0.1f);
  EXPECT_LT(Side(patch, 60), -0.95f);
  EXPECT_NEAR(Side(patch, 67), 0.0f, 0.02f);
  EXPECT_GT(Loudness(patch, 67), kAudible);
}

TEST_F(StereoTest, BothSidesAreFilteredAlikeAndStartAfresh) {
  Patch patch = Plain();
  patch.wave = patch.second_wave = Wave::kSaw;
  patch.second_level = patch.stereo = 1.0f;  // The same on each side.
  patch.cutoff_hz = 300.0f;
  patch.resonance = 0.6f;
  std::vector<float> first;
  for (int round = 0; round < 2; ++round) {
    synth.NoteOn(45, 1.0f);
    for (size_t i = 0; i < 3000; ++i) {
      const Frame frame = synth.Next(patch);
      ASSERT_NEAR(frame.left, frame.right, 1e-6f) << i;
      if (round == 0) first.push_back(frame.right);
      ASSERT_NEAR(frame.right, first[i], 1e-6f) << i;
    }
    synth.Silence();
  }
}

TEST_F(SynthTest, EveryControlCanBeRouted) {
  Patch still = plain;
  still.wave = still.second_wave = Wave::kPulse;
  still.interval_semitones = 5.0f;
  still.first_level = still.second_level = 0.5f;
  still.cutoff_hz = 800.0f;
  still.resonance = 0.3f;
  const auto play = [&](const Patch& patch) {
    synth = Synth();
    synth.Prepare(kRate);
    synth.NoteOn(60, 1.0f);
    synth.NoteOn(67, 1.0f);  // Spread leaves a single note alone.
    synth.Wheel(1.0f);
    return Render(patch, 0.3f);
  };
  const auto before = play(still);
  EXPECT_EQ(play(still), before);
  for (const Source& source : kSources) {
    for (const Route& route : kRoutes) {
      Patch patch = still;
      patch.*source.depths.*route.depth = route.starts[source.index];
      EXPECT_NE(play(patch), before) << source.name << " to " << route.name;
    }
  }
}

TEST_F(SynthTest, VelocityMovesEachNoteByItself) {
  Patch patch = plain;
  patch.velocity = 0.0f;
  patch.by_velocity.tune_semitones = 12.0f;
  synth.NoteOn(48, 1.0f);
  synth.NoteOn(55, 0.5f);
  for (float note : {60.0f, 61.0f}) EXPECT_GT(Loudness(patch, note), kAudible) << note;
  for (float note : {48.0f, 54.0f, 55.0f, 67.0f}) EXPECT_LT(Loudness(patch, note), kGone) << note;
}

TEST_F(SynthTest, TheWheelMovesEveryNoteThatPlays) {
  Patch patch = plain;
  patch.by_wheel.tune_semitones = 12.0f;
  for (int note : {48, 55}) synth.NoteOn(note, 1.0f);
  for (float note : {48.0f, 55.0f}) EXPECT_GT(Loudness(patch, note), kAudible) << note;
  synth.Wheel(0.5f);
  Render(patch, 0.1f);
  for (float note : {54.0f, 61.0f}) EXPECT_GT(Loudness(patch, note), kAudible) << note;
  EXPECT_LT(Loudness(patch, 48.0f), kGone);
  synth.Silence();  // Nobody moved the wheel.
  synth.NoteOn(48, 1.0f);
  EXPECT_GT(Loudness(patch, 54.0f), kAudible);
}

TEST_F(SynthTest, EveryNoteGoesThroughTheChosenFilter) {
  Patch patch = plain;
  patch.wave = Wave::kSaw;
  patch.cutoff_hz = 500.0f;
  // The notes, then the 16th harmonic of each, two octaves and more over the cutoff.
  const auto play = [&](FilterType type, FilterSlope slope) {
    patch.filter_type = type;
    patch.filter_slope = slope;
    synth.Silence();
    for (int note : {48, 55}) synth.NoteOn(note, 1.0f);
    Render(patch, 0.1f);
    std::vector<float> heard;
    for (float note : {48.0f, 55.0f, 48.0f + 48.0f, 55.0f + 48.0f})
      heard.push_back(Loudness(patch, note));
    return heard;
  };
  const auto low = play(FilterType::kLowPass, FilterSlope::k12);
  const auto steep = play(FilterType::kLowPass, FilterSlope::k24);
  const auto high = play(FilterType::kHighPass, FilterSlope::k12);
  for (size_t note : {0u, 1u}) {
    EXPECT_LT(high[note], low[note] / 5) << note;
    EXPECT_GT(high[note + 2], 5 * low[note + 2]) << note;
    EXPECT_LT(steep[note + 2], low[note + 2] / 3) << note;
  }
}

TEST_F(SynthTest, DriveThickensEachNoteByItself) {
  Patch patch = plain;
  patch.level = 0.05f;  // Where the chord doesn't bend.
  const float meeting = 69.0f + 12.0f * std::log2((2.0f * Hz(48) + Hz(55)) / 440.0f);
  const auto play = [&](float drive_db) {
    patch.drive_db = drive_db;
    synth.Silence();
    for (int note : {48, 55}) synth.NoteOn(note, 1.0f);
    Render(patch, 0.1f);
    return std::pair(Loudness(patch, 48.0f + 19.02f) / Loudness(patch, 48),
                     Loudness(patch, meeting) / Loudness(patch, 48));
  };
  const auto [third, met] = play(0.0f);
  const auto [driven_third, driven_met] = play(24.0f);
  EXPECT_GT(driven_third, 2.0f * third);
  EXPECT_LT(met, 0.01f);
  EXPECT_LT(driven_met, 0.01f);
}

TEST_F(SynthTest, TrackingOpensTheFilterForHigherNotes) {
  Patch patch = plain;
  patch.wave = Wave::kPulse;
  patch.pulse_width = 0.5f;
  patch.cutoff_hz = 500.0f;
  const auto third_harmonic = [&](float tracking, int note) {
    patch.key_track = tracking;
    synth.Silence();
    synth.NoteOn(note, 1.0f);
    Render(patch, 0.1f);
    return Loudness(patch, static_cast<float>(note) + 19.02f) /
           Loudness(patch, static_cast<float>(note));
  };
  const float middle = third_harmonic(0.0f, 60);
  EXPECT_LT(third_harmonic(0.0f, 84), 0.7f * middle);
  EXPECT_NEAR(third_harmonic(1.0f, 60), middle, 0.05f * middle);  // Middle C stays put.
  EXPECT_NEAR(third_harmonic(1.0f, 84), middle, 0.05f * middle);
}

TEST_F(SynthTest, ANoteGlidesFromTheLastOneStruck) {
  Patch patch = plain;
  patch.glide_s = 0.4f;
  synth.NoteOn(60, 1.0f);  // Nothing to slide from.
  EXPECT_GT(Loudness(patch, 60), kAudible);
  const float settled = Loudness(patch, 60);
  synth.NoteOn(72, 1.0f);
  EXPECT_LT(Loudness(patch, 72), 0.7f * settled);
  EXPECT_NEAR(Loudness(patch, 60), settled, 0.2f * settled);  // The first stays where it is.
  Render(patch, 1.0f);
  EXPECT_NEAR(Loudness(patch, 72), settled, 0.1f * settled);
  synth.Silence();  // Starting over, there is nothing to slide from again.
  synth.NoteOn(60, 1.0f);
  EXPECT_NEAR(Loudness(patch, 60), settled, 0.01f * settled);
}

TEST_F(SynthTest, BendMovesEveryNote) {
  for (int note : {60, 67}) synth.NoteOn(note, 1.0f);
  synth.Bend(2.0f);
  EXPECT_GT(Loudness(plain, 62), kAudible);
  EXPECT_GT(Loudness(plain, 69), kAudible);
}

TEST_F(SynthTest, VelocityScalesEachNote) {
  synth.NoteOn(60, 1.0f);
  synth.NoteOn(67, 0.25f);
  Render(plain, 0.1f);
  EXPECT_NEAR(Loudness(plain, 67) / Loudness(plain, 60), 0.25f, 0.05f);
  // The knob says how much.
  Patch patch = plain;
  patch.velocity = 0.5f;
  Render(patch, 0.1f);
  EXPECT_NEAR(Loudness(patch, 67) / Loudness(patch, 60), 0.625f, 0.05f);
  patch.velocity = 0.0f;
  Render(patch, 0.1f);
  EXPECT_NEAR(Loudness(patch, 67) / Loudness(patch, 60), 1.0f, 0.05f);
}

TEST_F(SynthTest, MovingAKnobDoesNotClick) {
  synth.NoteOn(45, 1.0f);
  synth.NoteOn(52, 1.0f);
  Patch patch = plain;
  patch.cutoff_hz = 1000.0f;
  auto out = Render(patch, 0.5f);
  const float before = LargestStep(out);
  for (const auto& move : std::vector<void (*)(Patch&)>{
           [](Patch& p) { p.level = 0.02f; }, [](Patch& p) { p.cutoff_hz = 300.0f; },
           [](Patch& p) { p.second_level = 1.0f; }, [](Patch& p) { p.resonance = 0.5f; },
           [](Patch& p) { p.level = 0.2f; }, [](Patch& p) { p.stereo = 1.0f; },
           [](Patch& p) { p.unison = 7; }, [](Patch& p) { p.unison = 2; },
           [](Patch& p) { p.envelope.level_db = -20.0f; }}) {
    move(patch);
    out = {out.back()};
    for (float sample : Render(patch, 0.1f)) out.push_back(sample);
    EXPECT_LT(LargestStep(out), 3.0f * before);
  }
}

TEST_F(SynthTest, AJumpOfTheWheelOrVelocityDoesNotClick) {
  Patch patch = plain;
  patch.velocity = 0.0f;
  patch.by_velocity.level_db = patch.by_wheel.level_db = -40.0f;
  synth.NoteOn(45, 0.0f);
  auto out = Render(patch, 0.5f);
  const float before = LargestStep(out);
  for (const auto& jump : std::vector<void (*)(Synth&)>{
           [](Synth& s) { s.Wheel(1.0f); }, [](Synth& s) { s.Wheel(0.0f); },
           [](Synth& s) { s.NoteOn(45, 1.0f); }, [](Synth& s) { s.NoteOn(45, 0.0f); }}) {
    jump(synth);
    out = {out.back()};
    for (float sample : Render(patch, 0.1f)) out.push_back(sample);
    EXPECT_LT(LargestStep(out), 1.5f * before);
  }
}

TEST_F(SynthTest, ChangingTheFilterOrDriveDoesNotClick) {
  Patch from = plain;
  from.cutoff_hz = 100.0f;
  from.filter_type = FilterType::kHighPass;  // Hardly anything, so a jump stands out.
  const auto step = [&](void (*change)(Patch&)) {
    Patch patch = from;
    synth.Silence();
    synth.NoteOn(33, 1.0f);
    auto out = Render(patch, 0.5f);
    change(patch);
    for (float sample : Render(patch, 0.1f)) out.push_back(sample);
    return LargestStep(out);
  };
  const float steady = step([](Patch&) {});
  EXPECT_LT(step([](Patch& p) { p.filter_type = FilterType::kLowPass; }), steady + 0.002f);
  EXPECT_LT(step([](Patch& p) { p.filter_slope = FilterSlope::k48; }), steady + 0.002f);
  from.filter_type = FilterType::kLowPass;
  from.drive_db = 24.0f;  // The driven wave is steeper by itself.
  const float driven = step([](Patch&) {});
  from.drive_db = 0.0f;
  EXPECT_LT(step([](Patch& p) { p.drive_db = 24.0f; }), driven + 0.002f);
}

TEST_F(SynthTest, EveryKnobReachesAHeldNote) {
  using All = std::array<float, sizeof(Controls::Values) / sizeof(float)>;
  Controls controls, there;
  controls.Snap(plain);
  const auto from = std::bit_cast<All>(controls.now);
  Patch turned;
  turned.tune_semitones = 5.0f;
  turned.pulse_width = 0.9f;
  turned.detune_cents = 40.0f;
  turned.first_level = 0.3f;
  turned.noise_level = 0.6f;
  turned.resonance = 0.8f;
  turned.drive_db = 12.0f;
  turned.stereo = 0.4f;
  there.Snap(turned);
  controls.Follow(turned, 1.0f);
  const auto to = std::bit_cast<All>(there.now), now = std::bit_cast<All>(controls.now);
  for (size_t i = 0; i < to.size(); ++i) {
    EXPECT_NE(from[i], to[i]) << "knob " << i << " wasn't turned";
    EXPECT_NEAR(now[i], to[i], 1e-4f) << "knob " << i;
  }
}

TEST_F(SynthTest, TurningUpTheDriveReachesAHeldNote) {
  Patch patch = plain;
  patch.cutoff_hz = 100.0f;
  synth.NoteOn(45, 1.0f);
  Render(patch, 0.3f);
  const float before = Peak(Render(patch, 0.1f));
  patch.drive_db = 24.0f;
  Render(patch, 0.1f);
  EXPECT_GT(Peak(Render(patch, 0.1f)), 1.5f * before);
}

TEST_F(SynthTest, AnythingStaysFiniteAndBoundedAtEverySampleRate) {
  std::minstd_rand random(1);
  const auto along = [&](float low, float high) {
    return std::uniform_real_distribution<float>(low, high)(random);
  };
  for (float rate : {8000.0f, 44100.0f, 192000.0f}) {
    synth.Prepare(rate);
    for (int i = 0; i < 30; ++i) {
      Patch patch;
      patch.wave = static_cast<Wave>(random() % 3);
      patch.second_wave = static_cast<Wave>(random() % 3);
      patch.interval_semitones = along(-24, 24);
      patch.second_level = patch.level = 1.0f;
      patch.unison = static_cast<int>(1 + random() % 7);
      patch.detune_cents = along(0, 100);
      patch.spread = along(0, 1);
      patch.filter_type = static_cast<FilterType>(random() % 4);
      patch.filter_slope = static_cast<FilterSlope>(random() % 3);
      patch.drive_db = along(0, 24);
      patch.stereo = along(0, 1);
      patch.cutoff_hz = along(20, 20000);
      patch.resonance = along(0, 1);
      patch.lfo_hz = along(0.05f, 20);
      for (const Source& source : kSources)
        for (const Route& route : kRoutes)
          patch.*source.depths.*route.depth = along(-route.span, route.span);
      synth.NoteOn(static_cast<int>(random() % 128), along(0, 1));
      synth.Wheel(along(0, 1));
      for (int s = 0; s < 1000; ++s) {
        const Frame frame = synth.Next(patch);
        for (float sample : {frame.left, frame.right}) {
          ASSERT_TRUE(std::isfinite(sample)) << i;
          ASSERT_LE(std::abs(sample), 1.0f) << i;
        }
      }
    }
  }
}

// A chord should have more weight than one note, not more distortion.
TEST_F(SynthTest, AChordAtTheUsualLevelIsClean) {
  Patch patch = plain;
  patch.level = Patch().level;
  for (int note : {48, 55, 64, 71}) synth.NoteOn(note, 1.0f);
  Render(patch, 0.1f);
  const float note = Loudness(patch, 48);
  EXPECT_LT(Loudness(patch, 48.0f - 9.0f), 0.01f * note);
  // Where the lowest two would meet if they distorted: twice one, plus the other.
  const float meeting = 69.0f + 12.0f * std::log2((2.0f * Hz(48) + Hz(55)) / 440.0f);
  EXPECT_LT(Loudness(patch, meeting), 0.03f * note);
}

TEST_F(SynthTest, ReleaseAllFadesAndSilenceStopsDead) {
  for (int note : {60, 64, 67}) synth.NoteOn(note, 1.0f);
  Render(plain, 0.1f);
  Synth other = synth;
  synth.ReleaseAll();
  EXPECT_GT(Peak(Render(plain, 0.005f)), 0.01f);
  Render(plain, 0.1f);
  EXPECT_EQ(Sounding(), 0);
  other.Silence();
  EXPECT_EQ(other.Next(plain).left, 0.0f);
  EXPECT_EQ(other.sounding(), 0u);
}

}  // namespace
}  // namespace polymoon
