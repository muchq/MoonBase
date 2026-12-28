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
    synth.NoteOn(i % 3 == 0 ? 60 : 40 + i, i % 2 == 0 ? 1.0f : 0.1f);
    for (float sample : Play(0.0313f).left) out.push_back(sample);
  }
  EXPECT_GT(Peak(out), 0.1f);
  EXPECT_LT(LargestStep(out), 0.03f);
}

TEST_F(SynthTest, AShellStillRingsUnderTheNextHit) {
  Alone(kNoise);
  patch.contours[kNoise] = {.decay_s = 0.01f};
  patch.shell_mix = 1.0f;
  patch.shell_hz = 300.0f;
  patch.ring_s = 4.0f;
  synth.NoteOn(60, 1.0f);
  const float before = Tone(Part(Play(0.5f).left, 0.3f, 0.5f), 300.0f, kRate);
  patch.contours[kNoise] = {.attack_s = 0.5f};
  synth.NoteOn(60, 1.0f);
  const auto after = Play(0.2f).left;
  EXPECT_GT(before, 0.002f);
  EXPECT_GT(Tone(after, 300.0f, kRate), 0.5f * before);
}

// Only the next hit has what the knobs say now.
TEST_F(SynthTest, AHitKeepsWhatItWasStruckWith) {
  patch.levels = {0.0f, 0.5f, 0.0f};
  patch.shell_mix = 0.5f;
  const auto change = [&](int what) {
    if (what == 0) patch.metal = Metal::kRing;
    if (what == 1) patch.material = Material::kCan;
    if (what == 2) patch.choke = true;
    if (what == 3) patch.contours[kMetal].decay_s = 0.05f;
  };
  const Patch initial = patch;
  for (int what = 0; what < 4; ++what) {
    std::array<std::vector<float>, 2> first, second;
    for (int run : {0, 1}) {
      patch = initial;
      synth.Silence();
      synth.NoteOn(60, 1.0f);
      synth.NoteOff(60);
      Play(0.02f);
      if (run == 1) change(what);
      first[run] = Play(0.1f).left;
      synth.NoteOn(60, 1.0f);
      synth.NoteOff(60);
      second[run] = Play(0.1f).left;
    }
    EXPECT_GT(Peak(first[0]), 0.02f);
    EXPECT_EQ(first[0], first[1]) << what;
    EXPECT_NE(second[0], second[1]) << what;
  }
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

// As the harder a skin is struck, the more it stretches.
TEST_F(SynthTest, ASofterBounceDropsLess) {
  Alone(kBoom);
  patch.boom_hz = 100.0f;
  patch.drop_semitones = 36.0f;
  patch.drop_s = 0.1f;
  patch.contours[kBoom] = {.decay_s = 1.0f, .hits = 3.0f, .gap_s = 0.4f, .bounce = 0.5f};
  const auto out = Hit(1.0f);
  const auto cycles = [&](float from) {
    int count = 0;
    const auto part = Part(out, from, from + 0.05f);
    for (size_t i = 1; i < part.size(); ++i) count += part[i - 1] < 0.0f && part[i] >= 0.0f;
    return count;
  };
  EXPECT_GT(cycles(0.0f), cycles(0.4f) + 3);
  EXPECT_GT(cycles(0.4f), cycles(0.6f) + 1);
  EXPECT_GT(cycles(0.6f), 5);  // As many as with no drop.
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
// By Tune, the key and the wheel alike.
TEST_F(SynthTest, EveryPitchMovesAsOne) {
  const auto octave = [&](float hz) {
    patch.key_track = 0.0f;
    const auto up = [&](int note) {
      const auto out = Hit(1.0f, note);
      return Tone(out, 2.0f * hz, kRate) / Tone(out, hz, kRate);
    };
    EXPECT_LT(up(72), 0.5f);
    patch.key_track = 1.0f;
    EXPECT_GT(up(72), 2.0f) << "key";
    patch.key_track = 0.0f;
    patch.tune_semitones = 12.0f;
    EXPECT_GT(up(60), 2.0f) << "tune";
    patch.tune_semitones = 0.0f;
    synth.Bend(12.0f);
    EXPECT_GT(up(60), 2.0f) << "bend";
    synth.Bend(0.0f);
  };
  Alone(kBoom);
  patch.boom_hz = 200.0f;
  patch.drop_semitones = 0.0f;
  patch.contours[kBoom] = {.hold_s = 1.0f};
  octave(200.0f);
  Alone(kMetal);
  patch.contours[kMetal] = {.hold_s = 1.0f};
  octave(205.3f);
  Alone(kNoise);
  patch.contours[kNoise] = {.decay_s = 0.01f};
  patch.shell_mix = 1.0f;
  patch.shell_hz = 300.0f;
  patch.ring_s = 2.0f;
  octave(300.0f);
}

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
TEST_F(SynthTest, TheShellRingsOnWhileNoneOfItIsHeard) {
  Alone(kNoise);
  patch.contours[kNoise] = {.decay_s = 0.01f};
  patch.shell_mix = 0.5f;
  patch.ring_s = 2.0f;
  patch.by_lfo.shell_mix = 0.5f;
  patch.swing = {.hz = 2.0f, .shape = audio::LfoShape::kSquare, .run = audio::LfoRun::kNote};
  const auto out = Hit(0.8f);
  const float first = Peak(Part(out, 0.05f, 0.2f));
  const float later = Peak(Part(out, 0.55f, 0.7f));
  EXPECT_LT(Peak(Part(out, 0.4f, 0.48f)), 0.1f * later);
  EXPECT_GT(later, 0.05f * first);
  EXPECT_LT(later, 0.5f * first);  // It has been dying away all along.
}

// It takes a while to get going.
TEST_F(SynthTest, ALowFilterIsHeardAfterAShortHit) {
  Alone(kNoise);
  patch.levels[kNoise] = 1.0f;
  patch.contours[kNoise] = {.decay_s = 0.002f};
  patch.filters[kNoise] = {audio::FilterType::kLowPass, audio::FilterSlope::k48, 60.0f, 0.9f};
  EXPECT_GT(Peak(Hit(0.5f)), 0.001f);
  EXPECT_EQ(Peak(Part(Hit(5.0f), 4.0f, 5.0f)), 0.0f);
}

TEST_F(SynthTest, AResonantFilterRingsOnAfterItsHit) {
  Alone(kNoise);
  patch.contours[kNoise] = {.decay_s = 0.002f};
  patch.filters[kNoise] = {audio::FilterType::kBandPass, audio::FilterSlope::k12, 100.0f, 1.0f};
  const auto out = Hit(0.2f);
  EXPECT_GT(Peak(Part(out, 0.05f, 0.07f)), 0.2f * Peak(Part(out, 0.01f, 0.03f)));
}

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

// Rather than taking the ones before it along.
TEST_F(SynthTest, ALfoThatStartsWithAHitIsThatHitsAlone) {
  Alone(kBoom);
  patch.drop_semitones = 0.0f;
  patch.boom_hz = 400.0f;
  patch.contours[kBoom] = {.hold_s = 1.0f};
  patch.velocity = 1.0f;
  patch.by_lfo.level_db = 12.0f;
  patch.level = 0.2f;
  for (const auto run : {audio::LfoRun::kNote, audio::LfoRun::kOnce}) {
    patch.swing = {.hz = 0.5f, .shape = audio::LfoShape::kRandom, .run = run};
    // A hit that another follows, which `velocity` can make silent.
    const auto pair = [&](float velocity) {
      Synth fresh;
      std::vector<float> out;
      fresh.Prepare(kRate);
      fresh.NoteOn(60, 1.0f);
      for (int i = 0; i < 9600; ++i) out.push_back(2.0f * std::atanh(fresh.Next(patch).left));
      if (velocity >= 0.0f) fresh.NoteOn(62, velocity);
      for (int i = 0; i < 9600; ++i) out.push_back(2.0f * std::atanh(fresh.Next(patch).left));
      return out;
    };
    const auto alone = pair(-1.0f), under = pair(0.0f), both = pair(1.0f);
    std::vector<float> second;
    for (size_t i = 0; i < alone.size(); ++i) {
      ASSERT_NEAR(alone[i], under[i], 1e-5f) << i;
      second.push_back(both[i] - alone[i]);
    }
    // And that one is at its own level from the start.
    const float start = Rms(Part(second, 0.205f, 0.215f)), end = Rms(Part(second, 0.3f, 0.31f));
    EXPECT_GT(end, 0.001f);
    EXPECT_NEAR(start / end, 1.0f, 0.03f);
    EXPECT_GT(std::abs(end / Rms(Part(alone, 0.1f, 0.11f)) - 1.0f), 0.05f);
  }
}

TEST_F(SynthTest, AHarderHitCanLastLonger) {
  for (const Layer layer : {kNoise, kMetal, kBoom}) {
    patch = {};
    Alone(layer);
    patch.contours[layer] = {.decay_s = 0.1f};
    constexpr std::array kDepths{&Depths::noise_decay_octaves, &Depths::metal_decay_octaves,
                                 &Depths::boom_decay_octaves};
    patch.by_velocity.*kDepths[layer] = 2.0f;
    EXPECT_GT(Peak(Part(Hit(0.5f), 0.2f, 0.3f)), 0.005f) << layer;
    EXPECT_EQ(Peak(Part(Hit(0.5f, 60, 0.0f), 0.2f, 0.3f)), 0.0f) << layer;
    EXPECT_NEAR(Length(patch), 0.4f, 0.001f) << layer;
  }
}

// They move in steps, whose edges would be heard as a buzz at 3 kHz either side of the sound.
TEST_F(SynthTest, MovingAControlAddsNoBuzz) {
  Alone(kBoom);
  patch.boom_hz = 1000.0f;
  patch.drop_semitones = 0.0f;
  patch.contours[kBoom] = {.hold_s = 2.0f};
  patch.level = 0.1f;
  patch.by_lfo.level_db = 12.0f;
  patch.swing = {.hz = 20.0f, .shape = audio::LfoShape::kTriangle};
  const auto out = Hit(1.0f);
  EXPECT_GT(Tone(out, 1000.0f, kRate), 0.03f);
  float buzz = 0.0f;
  for (int i = -8; i <= 8; ++i)
    buzz = std::max(buzz, Tone(out, 4000.0f + 10.0f * static_cast<float>(i), kRate));
  EXPECT_LT(buzz, 3e-4f * Tone(out, 1000.0f, kRate));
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

// A host may stop a plug-in once its tail is over.
TEST_F(SynthTest, LengthIsLongEnoughForWhateverMovesOrRings) {
  Alone(kNoise);
  patch.contours[kNoise] = {.decay_s = 0.02f};
  const Patch plain = patch;
  const auto over = [&] {
    const float length = Length(patch);
    const auto out = Hit(length + 0.2f);
    EXPECT_GT(Peak(out), 0.02f);
    EXPECT_LT(Peak(Part(out, length, length + 0.2f)), 0.01f * Peak(out)) << length;
  };
  patch.shell_mix = 1.0f;
  patch.ring_s = 0.1f;
  patch.by_velocity.ring_octaves = 4.0f;
  over();
  patch.by_velocity = {};
  patch.by_envelope.ring_octaves = 4.0f;
  patch.spare = {.hold_s = 2.0f};
  over();
  patch.by_envelope = {};
  patch.ring_s = 1.0f;
  patch.drive_db = 36.0f;
  over();
  // The boom keeps pushing the shell at its own pitch.
  Alone(kBoom);
  patch.contours[kBoom] = {.decay_s = 0.5f};
  patch.boom_hz = patch.shell_hz = 60.0f;
  patch.drop_semitones = patch.drive_db = 0.0f;
  patch.ring_s = 2.0f;
  over();
  patch = plain;
  patch.drive_db = 36.0f;
  patch.filters[kNoise] = {audio::FilterType::kBandPass, audio::FilterSlope::k12, 40.0f, 1.0f};
  over();
}

// Tune, the key and the wheel can all take a cutoff to the bottom, where it rings longest.
TEST_F(SynthTest, LengthAllowsForACutoffThatIsTunedDown) {
  const auto over = [&](const char* what, int note = 60) {
    const float length = Length(patch);
    const auto out = Hit(length + 0.5f, note);
    EXPECT_GT(Peak(out), 0.003f) << what;
    EXPECT_LT(Peak(Part(out, length, length + 0.5f)), 1e-3f) << what << " " << length;
  };
  for (const auto slope : {audio::FilterSlope::k12, audio::FilterSlope::k48}) {
    patch = {};
    Alone(kNoise);
    patch.levels[kNoise] = patch.level = 1.0f;
    patch.contours[kNoise] = {.decay_s = 0.02f};
    patch.filters[kNoise] = {audio::FilterType::kLowPass, slope, 320.0f, 1.0f};
    const Patch plain = patch;
    patch.key_track = 1.0f;
    over("key", 12);
    patch = plain;
    patch.tune_semitones = -24.0f;
    over("tune");
    patch = plain;
    patch.by_lfo.tune_semitones = 24.0f;
    patch.swing = {.hz = 0.1f, .shape = audio::LfoShape::kSawUp, .run = audio::LfoRun::kNote};
    over("moved");
    patch = plain;
    patch.filters[kNoise].cutoff_hz = 30.0f;
    synth.Bend(-2.0f);
    over("wheel");
    synth.Bend(0.0f);
  }
}

// A knob takes a moment to get where it is put, and what it was doing until then is heard.
TEST_F(SynthTest, WhatRemainsAllowsForKnobsStillOnTheirWay) {
  Alone(kBoom);
  patch.levels[kBoom] = patch.level = patch.shell_mix = 1.0f;
  patch.contours[kBoom] = {.decay_s = 0.002f};
  patch.boom_hz = patch.shell_hz = 200.0f;
  patch.drop_semitones = 0.0f;
  patch.ring_s = 3.0f;
  const Patch shell = patch;
  Alone(kNoise);
  patch.levels[kNoise] = 1.0f;
  patch.shell_mix = 0.0f;
  patch.contours[kNoise] = {.decay_s = 0.1f};
  patch.filters[kNoise] = {audio::FilterType::kLowPass, audio::FilterSlope::k12, 40.0f, 1.0f};
  const Patch filter = patch;

  const auto over = [&](const char* what, const Patch& from, auto change) {
    patch = from;
    Hit(0.1f);
    change();
    Play(256.0f / kRate);
    const float left = synth.Remaining(patch);
    EXPECT_LT(left, 0.6f) << what;
    EXPECT_GT(Peak(Play(left).left), 1e-3f) << what;
    EXPECT_LT(Peak(Play(0.2f).left), 1e-3f) << what << " " << left;
    synth.Silence();
  };
  over("mix", shell, [&] { patch.shell_mix = 0.0f; });
  over("ring", shell, [&] { patch.ring_s = 0.05f; });
  Patch driven = shell;
  driven.drive_db = kDeepestDrive;
  over("driven mix", driven, [&] { patch.shell_mix = patch.drive_db = 0.0f; });
  Patch moved = shell;
  moved.shell_mix = 0.0f;
  moved.by_velocity.shell_mix = 1.0f;
  over("depth", moved, [&] { patch.by_velocity.shell_mix = 0.0f; });
  over("cutoff", filter, [&] { patch.filters[kNoise].cutoff_hz = 20000.0f; });
  over("resonance", filter, [&] { patch.filters[kNoise].resonance = 0.0f; });
}

TEST_F(SynthTest, ALevelTurnedDownLeavesItsFilterToRingOut) {
  Alone(kNoise);
  patch.levels[kNoise] = patch.level = 1.0f;
  patch.shell_mix = patch.drive_db = 0.0f;
  patch.contours[kNoise] = {.decay_s = 0.02f};
  patch.filters[kNoise] = {audio::FilterType::kLowPass, audio::FilterSlope::k12, 60.0f, 1.0f};
  Hit(0.05f);
  const auto kept = Play(0.6f).left;
  synth.Silence();
  Hit(0.05f);
  patch.levels[kNoise] = 0.0f;
  const float left = synth.Remaining(patch);
  const auto turned_down = Play(0.6f).left;
  ASSERT_GT(Peak(kept), 0.01f);
  for (size_t i = 0; i < kept.size(); ++i) ASSERT_NEAR(turned_down[i], kept[i], 1e-3f) << i;
  EXPECT_LT(Peak(Part(turned_down, left, 0.6f)), 1e-3f) << left;
}

TEST_F(SynthTest, WhatRemainsAllowsForABoomThatBuiltUpInTheShell) {
  Alone(kBoom);
  patch.levels[kBoom] = patch.level = patch.shell_mix = 1.0f;
  patch.contours[kBoom] = {.decay_s = 0.5f};
  patch.boom_hz = patch.shell_hz = 60.0f;
  patch.drop_semitones = 0.0f;
  patch.ring_s = 2.0f;
  Hit(0.6f);
  patch.levels[kBoom] = 0.0f;
  Play(0.1f);
  const float left = synth.Remaining(patch);
  EXPECT_GT(Peak(Play(left).left), 0.1f);
  EXPECT_LT(Peak(Play(0.5f).left), 1e-3f) << left;
}

TEST_F(SynthTest, OnlyAHitThatHadABoomAllowsForOneBuildingUp) {
  Alone(kNoise);
  patch.shell_mix = 1.0f;
  patch.drive_db = 0.0f;
  patch.contours[kNoise] = {.decay_s = 0.02f};
  patch.ring_s = 10.0f;
  Hit(0.01f);
  EXPECT_NEAR(synth.Remaining(patch), Length(patch), 0.1f);
  // Struck again without one, the shell still rings with the last.
  patch.levels[kBoom] = 0.5f;
  Hit(0.01f);
  const float boomed = synth.Remaining(patch);
  EXPECT_GT(boomed, 15.0f);
  patch.levels[kBoom] = 0.0f;
  synth.NoteOn(60, 1.0f);
  Play(0.01f);
  EXPECT_NEAR(synth.Remaining(patch), boomed, 0.5f);
  Hit(0.01f);
  EXPECT_NEAR(synth.Remaining(patch), Length(patch), 0.1f);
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
