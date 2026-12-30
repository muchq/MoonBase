#include "domains/media/apps/magpie/synth.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>

#include "domains/media/libs/audio/testing/signal.h"

namespace magpie {
namespace {

using audio::testing::LargestStep;
using audio::testing::Peak;
using audio::testing::Tone;

constexpr float kRate = 48000.0f;

Samples Sine(float hz, float seconds = 4.0f, float level = 0.5f, float rate = kRate) {
  Samples samples{.left = std::vector<float>(static_cast<size_t>(seconds * rate)), .rate = rate};
  for (size_t i = 0; i < samples.left.size(); ++i)
    samples.left[i] = level * std::sin(2.0f * std::numbers::pi_v<float> *
                                       std::fmod(hz * static_cast<float>(i) / rate, 1.0f));
  return samples;
}
// Each sample says where it is.
Samples Ramp(float seconds = 1.0f) {
  Samples samples{.left = std::vector<float>(static_cast<size_t>(seconds * kRate))};
  for (size_t i = 0; i < samples.left.size(); ++i)
    samples.left[i] = static_cast<float>(i) / static_cast<float>(samples.left.size());
  return samples;
}

// The recording and nothing else.
Patch Plain() {
  Patch patch;
  patch.level = 1.0f;
  patch.envelope = {.attack_s = 0.001f, .sustain = 1.0f, .release_s = 0.02f};
  return patch;
}

class SynthTest : public ::testing::Test {
 protected:
  SynthTest() {
    synth.Prepare(kRate);
    synth.Use(sine);
  }

  std::vector<float> Render(const Patch& patch, float seconds) {
    std::vector<float> left(static_cast<size_t>(seconds * kRate)), right(left.size());
    synth.Render(patch, left.data(), right.data(), static_cast<int>(left.size()));
    last_right = right;
    return left;
  }

  static constexpr float kHeadroom = 0.5f;
  const Recording sine{Sine(400.0f)};
  const Recording ramp{Ramp()};
  const Patch plain = Plain();
  Synth synth;
  std::vector<float> last_right;
};

TEST_F(SynthTest, SilentUntilANoteArrives) {
  EXPECT_EQ(Peak(Render(plain, 0.1f)), 0.0f);
  EXPECT_LT(synth.place(), 0.0f);
}

TEST_F(SynthTest, WithNoRecordingANoteIsSilent) {
  Synth empty;
  empty.Prepare(kRate);
  empty.NoteOn(60, 1.0f);
  std::vector<float> left(1000), right(1000);
  empty.Render(plain, left.data(), right.data(), 1000);
  EXPECT_EQ(Peak(left), 0.0f);
}

TEST_F(SynthTest, MiddleCPlaysTheRecordingAsItIs) {
  synth.NoteOn(60, 1.0f);
  const auto out = Render(plain, 0.5f);
  for (size_t i = 1000; i < out.size(); ++i)
    ASSERT_NEAR(out[i], kHeadroom * sine.samples().left[i], 0.005f) << i;
}

TEST_F(SynthTest, OtherKeysPlayItAtTheirPitch) {
  for (const auto& [note, hz] : {std::pair{72, 800.0f}, {48, 200.0f}, {67, 599.33f}}) {
    synth.Silence();
    synth.NoteOn(note, 1.0f);
    EXPECT_NEAR(Tone(Render(plain, 0.5f), hz, kRate), 0.25f, 0.005f) << note;
  }
}

TEST_F(SynthTest, TuneTheBendAndTheRecordingsOwnRateAllMoveThePitch) {
  Patch patch = plain;
  patch.tune_semitones = 12.0f;
  synth.NoteOn(60, 1.0f);
  EXPECT_NEAR(Tone(Render(patch, 0.5f), 800.0f, kRate), 0.25f, 0.005f);
  synth.Silence();
  synth.Bend(-12.0f);
  synth.NoteOn(60, 1.0f);
  EXPECT_NEAR(Tone(Render(plain, 0.5f), 200.0f, kRate), 0.25f, 0.005f);
  synth.Bend(0.0f);
  const Recording other(Sine(400.0f, 4.0f, 0.5f, 22050.0f));
  synth.Use(other);
  synth.Silence();
  synth.NoteOn(60, 1.0f);
  EXPECT_NEAR(Tone(Render(plain, 0.5f), 400.0f, kRate), 0.25f, 0.005f);
}

TEST_F(SynthTest, EachSideIsItsOwn) {
  Samples samples = Sine(400.0f);
  samples.right = Sine(700.0f).left;
  const Recording stereo(samples);
  synth.Use(stereo);
  synth.NoteOn(60, 1.0f);
  const auto left = Render(plain, 0.5f);
  EXPECT_NEAR(Tone(left, 400.0f, kRate), 0.25f, 0.005f);
  EXPECT_NEAR(Tone(last_right, 700.0f, kRate), 0.25f, 0.005f);
  EXPECT_LT(Tone(left, 700.0f, kRate), 0.002f);
}

TEST_F(SynthTest, AChordSoundsEveryNoteAndReleasingOneLeavesTheRest) {
  for (int note : {60, 72}) synth.NoteOn(note, 0.5f);
  Render(plain, 0.1f);
  synth.NoteOff(72);
  Render(plain, 0.1f);
  const auto out = Render(plain, 0.5f);
  EXPECT_LT(Tone(out, 800.0f, kRate), 1e-3f);
  EXPECT_GT(Tone(out, 400.0f, kRate), 0.05f);
}

TEST_F(SynthTest, StartAndEndAreWhereItPlaysFromAndTo) {
  synth.Use(ramp);
  Patch patch = plain;
  patch.start = 0.25f;
  patch.end = 0.5f;
  synth.NoteOn(60, 1.0f);
  const auto out = Render(patch, 0.4f);
  EXPECT_NEAR(out[1000], kHeadroom * (0.25f + 1000.0f / 48000.0f), 0.005f);
  EXPECT_NEAR(out[11900], kHeadroom * 0.498f, 0.005f);
  EXPECT_EQ(out[12200], 0.0f);
  // Without a click.
  EXPECT_LT(LargestStep({out.begin() + 6000, out.end()}), 0.01f);
}

TEST_F(SynthTest, AnEndBeforeTheStartIsNoTrouble) {
  Patch patch = plain;
  patch.start = 0.8f;
  patch.end = 0.2f;
  for (bool loop : {false, true}) {
    patch.loop = loop;
    synth.NoteOn(60, 1.0f);
    EXPECT_LE(Peak(Render(patch, 0.2f)), 0.6f);
  }
  patch.start = patch.end = patch.loop_start = 1.0f;
  synth.NoteOn(60, 1.0f);
  EXPECT_LE(Peak(Render(patch, 0.2f)), 0.6f);
}

TEST_F(SynthTest, LoopedItGoesOnForAsLongAsTheKeyIsDown) {
  Patch patch = plain;
  synth.NoteOn(60, 1.0f);
  Render(patch, 5.0f);
  EXPECT_EQ(Peak(Render(patch, 0.1f)), 0.0f);
  patch.loop = true;
  synth.NoteOn(60, 1.0f);
  Render(patch, 5.0f);
  EXPECT_NEAR(Tone(Render(patch, 0.5f), 400.0f, kRate), 0.25f, 0.02f);
  synth.NoteOff(60);
  Render(patch, 0.1f);
  EXPECT_EQ(Peak(Render(patch, 0.1f)), 0.0f);
}

TEST_F(SynthTest, ALoopIsAsLongAsItsMarkersSay) {
  synth.Use(ramp);
  Patch patch = plain;
  patch.loop = true;
  patch.loop_start = 0.25f;
  patch.end = 0.75f;
  synth.NoteOn(60, 1.0f);
  const auto out = Render(patch, 3.0f);
  // Half a second round, from three quarters of one on.
  for (size_t at : {20000u, 40000u, 64000u, 100000u})
    EXPECT_NEAR(out[at + 24000], out[at], 1e-3f) << at;
  EXPECT_NEAR(out[36000 + 100], kHeadroom * (0.25f + 100.0f / 48000.0f), 0.005f);
}

TEST_F(SynthTest, GoingRoundALoopDoesNotClick) {
  // A loop of 20.37 waves, which would jump.
  Patch patch = plain;
  patch.loop = true;
  patch.loop_start = 0.5f;
  patch.end = 0.5f + 20.37f / 1600.0f;
  synth.NoteOn(60, 1.0f);
  const auto out = Render(patch, 4.0f);
  EXPECT_LT(LargestStep(out), 1.3f * 0.25f * 2.0f * std::numbers::pi_v<float> * 400.0f / kRate);
}

TEST_F(SynthTest, MovingTheMarkersUnderANoteDoesNotClick) {
  Patch patch = plain;
  patch.loop = true;
  synth.NoteOn(60, 1.0f);
  std::vector<float> out;
  const auto add = [&](float seconds) {
    const auto more = Render(patch, seconds);
    out.insert(out.end(), more.begin(), more.end());
  };
  add(0.5f);
  for (float end : {0.126f, 0.9f, 0.05f, 0.3f, 0.051f, 0.052f, 0.0515f}) {
    patch.end = end;
    patch.loop_start = end / 2.0f;
    add(0.0503f);
  }
  EXPECT_LT(LargestStep(out), 0.03f);
}

TEST_F(SynthTest, StrikingAKeyAgainDoesNotClick) {
  Patch patch = plain;
  patch.envelope.attack_s = 0.01f;
  synth.NoteOn(60, 1.0f);
  auto out = Render(patch, 0.1008f);
  synth.NoteOn(60, 1.0f);
  const auto more = Render(patch, 0.1f);
  out.insert(out.end(), more.begin(), more.end());
  EXPECT_LT(LargestStep(out), 0.03f);
}

TEST_F(SynthTest, AnotherRecordingFadesOutTheNotesOfTheLast) {
  synth.NoteOn(60, 1.0f);
  auto out = Render(plain, 0.1008f);
  synth.Use(ramp);
  const auto more = Render(plain, 0.1f);
  out.insert(out.end(), more.begin(), more.end());
  EXPECT_LT(LargestStep(out), 0.03f);
  EXPECT_EQ(Peak({more.begin() + 200, more.end()}), 0.0f);
  synth.NoteOn(60, 1.0f);
  EXPECT_GT(Render(plain, 0.5f)[23000], 0.2f);
}

TEST_F(SynthTest, TheFilterAndItsRoutesShapeIt) {
  Patch patch = plain;
  patch.cutoff_hz = 100.0f;
  synth.NoteOn(60, 1.0f);
  EXPECT_LT(Tone(Render(patch, 0.5f), 400.0f, kRate), 0.03f);
  patch.by_wheel.cutoff_octaves = 7.0f;
  synth.Wheel(1.0f);
  Render(patch, 0.1f);
  EXPECT_GT(Tone(Render(patch, 0.5f), 400.0f, kRate), 0.2f);
}

TEST_F(SynthTest, TheEnvelopeCanMoveThePitch) {
  Patch patch = plain;
  patch.by_envelope.tune_semitones = 12.0f;
  synth.NoteOn(60, 1.0f);
  Render(patch, 0.1f);
  EXPECT_NEAR(Tone(Render(patch, 0.5f), 800.0f, kRate), 0.25f, 0.01f);
}

TEST_F(SynthTest, ASoftNoteIsAsSoftAsVelocitySays) {
  Patch patch = plain;
  for (const auto& [velocity, level] : {std::pair{0.0f, 0.25f}, {1.0f, 0.125f}}) {
    patch.velocity = velocity;
    synth.Silence();
    synth.NoteOn(60, 0.5f);
    EXPECT_NEAR(Tone(Render(patch, 0.5f), 400.0f, kRate), level, 0.005f);
  }
}

TEST_F(SynthTest, DriveAddsHarmonicsAndNoneOfItAddsNone) {
  Patch patch = plain;
  for (const auto& [db, least, most] : {std::tuple{0.0f, 0.0f, 1e-4f}, {24.0f, 0.03f, 1.0f}}) {
    patch.drive_db = db;
    synth.Silence();
    synth.NoteOn(60, 1.0f);
    Render(patch, 0.1f);
    const float third = Tone(Render(patch, 0.5f), 1200.0f, kRate);
    EXPECT_GE(third, least) << db;
    EXPECT_LE(third, most) << db;
  }
}

TEST_F(SynthTest, HoweverLoudItStaysWithinFullScale) {
  Patch patch = plain;
  patch.drive_db = 24.0f;
  patch.resonance = 1.0f;
  patch.cutoff_hz = 400.0f;
  patch.effects = {.echo = 1.0f, .echo_time_s = 0.01f, .echo_feedback = 0.9f, .reverb = 1.0f};
  const Recording loud(Sine(400.0f, 4.0f, 50.0f));
  synth.Use(loud);
  for (int note = 0; note < Synth::kVoices; ++note) synth.NoteOn(60 + 12 * (note % 3) + note, 1.0f);
  EXPECT_LE(Peak(Render(patch, 2.0f)), 1.0f);
}

TEST_F(SynthTest, EveryControlCanBeRouted) {
  Patch still = plain;
  still.level = 0.3f;
  still.cutoff_hz = 800.0f;
  still.resonance = 0.3f;
  const auto play = [&](const Patch& patch) {
    synth.Silence();
    synth.NoteOn(60, 1.0f);
    synth.Wheel(1.0f);
    return Render(patch, 0.3f);
  };
  play(still);  // The wheel gets there.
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
  synth.NoteOn(60, 1.0f);
  synth.NoteOn(48, 0.5f);
  Render(patch, 0.1f);
  const auto out = Render(patch, 1.0f);
  EXPECT_NEAR(Tone(out, 800.0f, kRate), 0.25f, 0.02f);
  EXPECT_NEAR(Tone(out, 282.84f, kRate), 0.25f, 0.02f);
  EXPECT_LT(Tone(out, 400.0f, kRate), 0.01f);
}

TEST_F(SynthTest, EveryNoteGoesThroughTheChosenFilter) {
  Patch patch = plain;
  patch.cutoff_hz = 400.0f;
  // At 200, 400 and 1600 Hz.
  const auto play = [&](FilterType type) {
    patch.filter_type = type;
    synth.Silence();
    for (int note : {48, 60, 84}) synth.NoteOn(note, 1.0f);
    Render(patch, 0.1f);
    const auto out = Render(patch, 0.5f);
    return std::array{Tone(out, 200.0f, kRate), Tone(out, 400.0f, kRate),
                      Tone(out, 1600.0f, kRate)};
  };
  const auto low = play(FilterType::kLowPass), high = play(FilterType::kHighPass),
             band = play(FilterType::kBandPass), notch = play(FilterType::kNotch);
  EXPECT_GT(low[0], 5.0f * low[2]);
  EXPECT_GT(high[2], 2.0f * high[0]);
  EXPECT_GT(band[1], 1.2f * band[0]);
  EXPECT_GT(band[1], 1.5f * band[2]);
  EXPECT_LT(notch[1], 0.2f * std::min(notch[0], notch[2]));
}

TEST_F(SynthTest, DriveThickensEachNoteByItself) {
  Patch patch = plain;
  patch.level = 0.1f;  // Where the chord doesn't bend.
  patch.drive_db = 24.0f;
  for (int note : {60, 67}) synth.NoteOn(note, 1.0f);
  Render(patch, 0.1f);
  const auto out = Render(patch, 1.0f);
  EXPECT_GT(Tone(out, 1200.0f, kRate), 0.05f * Tone(out, 400.0f, kRate));
  // Where the two would meet, if they shared one.
  const float fifth = 400.0f * std::exp2(7.0f / 12.0f);
  for (float hz : {800.0f - fifth, 2.0f * fifth - 400.0f, 800.0f + fifth})
    EXPECT_LT(Tone(out, hz, kRate), 0.002f * Tone(out, 400.0f, kRate)) << hz;
}

TEST_F(SynthTest, AKeyStruckAgainStartsAsIfFromSilence) {
  Patch patch = plain;
  patch.cutoff_hz = 300.0f;  // With plenty for the filter to remember.
  patch.resonance = 0.9f;
  patch.drive_db = 12.0f;
  synth.NoteOn(60, 1.0f);
  const auto first = Render(patch, 0.1f);
  Render(patch, 0.1337f);
  synth.NoteOn(60, 1.0f);
  const auto again = Render(patch, 0.1f);
  for (size_t i = 100; i < first.size(); ++i) ASSERT_EQ(again[i], first[i]) << i;
}

TEST_F(SynthTest, MovingAKnobDoesNotClick) {
  synth.NoteOn(60, 1.0f);
  Patch patch = plain;
  patch.cutoff_hz = 1000.0f;
  auto out = Render(patch, 0.5f);
  const float before = LargestStep(out);
  for (const auto& move : std::vector<void (*)(Patch&)>{
           [](Patch& p) { p.level = 0.02f; }, [](Patch& p) { p.level = 1.0f; },
           [](Patch& p) { p.cutoff_hz = 300.0f; }, [](Patch& p) { p.resonance = 0.5f; },
           [](Patch& p) { p.drive_db = 12.0f; }, [](Patch& p) { p.drive_db = 0.0f; },
           [](Patch& p) { p.by_envelope.level_db = -20.0f; }}) {
    move(patch);
    out = {out.back()};
    for (float sample : Render(patch, 0.1008f)) out.push_back(sample);
    EXPECT_LT(LargestStep(out), 4.0f * before);
  }
}

// As a preset or a host may, long after the last note.
TEST_F(SynthTest, TurningAnEffectDownInItsTailDoesNotCutItOff) {
  const EffectSettings loud{.echo = 1.0f,
                            .echo_time_s = 0.3f,
                            .echo_feedback = 0.9f,
                            .reverb = 1.0f,
                            .reverb_decay_s = 10.0f};
  for (const auto& turn : std::vector<void (*)(EffectSettings&)>{
           [](EffectSettings& e) { e.echo = e.reverb = 0.0f; },
           [](EffectSettings& e) { e.echo_feedback = 0.0f, e.reverb = 0.0f; },
           [](EffectSettings& e) { e.reverb_decay_s = 0.2f, e.echo = 0.0f; }}) {
    Patch patch = plain;
    patch.effects = loud;
    synth.Silence();
    synth.NoteOn(60, 1.0f);
    Render(patch, 0.5f);
    synth.NoteOff(60);
    auto out = Render(patch, 3.0037f);
    const float before = LargestStep({out.end() - 9600, out.end()});
    ASSERT_GT(before, 0.001f);
    turn(patch.effects);
    out = {out.back()};
    for (float sample : Render(patch, 0.5f)) out.push_back(sample);
    EXPECT_LT(LargestStep(out), 2.0f * before);
    EXPECT_GT(Peak({out.begin() + 200, out.begin() + 700}), 0.001f);
    // And it still ends.
    Render(patch, static_cast<float>(Effects::Tail(patch.effects)) + 0.5f);
    EXPECT_EQ(Peak(Render(patch, 0.1f)), 0.0f);
  }
}

TEST_F(SynthTest, AShorterEchoStillLeavesRoomForTheOneOnItsWay) {
  Patch patch = plain;
  patch.effects = {.echo = 1.0f, .echo_time_s = 1.0f, .echo_feedback = 0.0f};
  synth.NoteOn(60, 1.0f);
  Render(patch, 0.1f);
  synth.NoteOff(60);
  Render(patch, 0.1f);
  patch.effects.echo_time_s = 0.01f;
  EXPECT_GT(Peak(Render(patch, 1.5f)), 0.05f);
}

TEST_F(SynthTest, EchoesOutliveTheNoteAndThenThereIsExactlyNothing) {
  Patch patch = plain;
  patch.effects = {.echo = 0.8f,
                   .echo_time_s = 0.2f,
                   .echo_feedback = 0.5f,
                   .reverb = 0.5f,
                   .reverb_decay_s = 0.5f};
  synth.NoteOn(60, 1.0f);
  Render(patch, 0.05f);
  synth.NoteOff(60);
  Render(patch, 0.1f);
  EXPECT_GT(Peak(Render(patch, 0.3f)), 0.05f);
  const double tail = patch.envelope.release_s + Effects::Tail(patch.effects);
  Render(patch, static_cast<float>(tail));
  EXPECT_EQ(Peak(Render(patch, 0.5f)), 0.0f);
}

TEST_F(SynthTest, HowItIsCutUpDoesNotChangeTheSound) {
  Patch patch = plain;
  patch.loop = true;
  patch.effects = {.echo = 0.5f, .echo_time_s = 0.02f, .reverb = 0.5f};
  Synth other;
  other.Prepare(kRate);
  other.Use(sine);
  synth.NoteOn(64, 1.0f);
  other.NoteOn(64, 1.0f);
  const auto whole = Render(patch, 0.1f);
  std::vector<float> left(whole.size()), right(whole.size());
  for (size_t i = 0, count = 1; i < left.size(); i += count, count = count % 90 + 7)
    other.Render(patch, &left[i], &right[i], static_cast<int>(std::min(count, left.size() - i)));
  for (size_t i = 0; i < left.size(); ++i) ASSERT_NEAR(left[i], whole[i], 1e-5f) << i;
}

TEST_F(SynthTest, SaysWhereItIs) {
  synth.NoteOn(60, 1.0f);
  Render(plain, 1.0f);
  EXPECT_NEAR(synth.place(), 0.25f, 0.001f);
  Render(plain, 3.1f);
  EXPECT_LT(synth.place(), 0.0f);
}

TEST_F(SynthTest, SilenceIsAtOnce) {
  Patch patch = plain;
  patch.effects = {.echo = 1.0f, .reverb = 1.0f};
  synth.NoteOn(60, 1.0f);
  Render(patch, 0.5f);
  synth.Silence();
  EXPECT_EQ(Peak(Render(patch, 1.0f)), 0.0f);
}

}  // namespace
}  // namespace magpie
