#include "domains/media/apps/magpie/synth.h"

#include <gtest/gtest.h>

#include <algorithm>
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
    EXPECT_NEAR(out[at + 24000], out[at], at < 40000 ? 0.6f : 1e-3f) << at;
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
