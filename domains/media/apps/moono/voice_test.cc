#include "domains/media/apps/moono/voice.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>

#include "domains/media/libs/audio/testing/signal.h"

namespace moono {
namespace {

using audio::testing::LargestStep;
using audio::testing::Peak;

constexpr float kRate = 48000.0f;

float Tone(const std::vector<float>& samples, float hz) {
  return audio::testing::Tone(samples, hz, kRate);
}

constexpr FilterType kFilterTypes[] = {FilterType::kLowPass, FilterType::kHighPass,
                                       FilterType::kBandPass, FilterType::kNotch};
constexpr FilterSlope kFilterSlopes[] = {FilterSlope::k12, FilterSlope::k24, FilterSlope::k48};

// An even pulse, the filter wide open and a square envelope: what comes out is the oscillator.
Patch Plain() {
  Patch patch;
  patch.pulse_width = 0.5f;
  patch.cutoff_hz = 20000.0f;
  patch.resonance = 0.0f;
  patch.lfo = patch.envelope = patch.second_envelope = {};
  patch.attack_s = 0.001f;
  patch.sustain = 1.0f;
  patch.release_s = 0.01f;
  patch.level = 1.0f;
  return patch;
}

class VoiceTest : public ::testing::Test {
 protected:
  VoiceTest() { voice.Prepare(kRate); }

  std::vector<float> Render(const Patch& patch, float seconds) {
    std::vector<float> out(static_cast<size_t>(seconds * kRate));
    for (float& sample : out) sample = voice.Next(patch);
    return out;
  }

  // Rising zero crossings per second, interpolated at both ends.
  float Pitch(const Patch& patch, float seconds = 0.5f) {
    const auto out = Render(patch, seconds);
    float first = -1, last = -1;
    int cycles = -1;
    for (size_t i = 1; i < out.size(); ++i) {
      if (out[i - 1] < 0 && out[i] >= 0) {
        last = static_cast<float>(i) - out[i] / (out[i] - out[i - 1]);
        if (first < 0) first = last;
        ++cycles;
      }
    }
    return cycles > 0 ? static_cast<float>(cycles) * kRate / (last - first) : 0;
  }

  Voice voice;
};

TEST_F(VoiceTest, SilentUntilANoteArrives) {
  EXPECT_EQ(Peak(Render(Plain(), 0.1f)), 0.0f);
  voice.NoteOn(69, 1.0f);
  EXPECT_GT(Peak(Render(Plain(), 0.1f)), 0.3f);
}

TEST_F(VoiceTest, EveryWaveIsInTune) {
  for (Wave wave : {Wave::kSaw, Wave::kPulse, Wave::kTriangle}) {
    Patch patch = Plain();
    patch.wave = wave;
    voice.Silence();
    voice.NoteOn(69, 1.0f);
    EXPECT_NEAR(Pitch(patch), 440.0f, 0.5f) << static_cast<int>(wave);
  }
}

TEST_F(VoiceTest, OscillatorDoesNotAlias) {
  Patch patch = Plain();
  for (Wave wave : {Wave::kSaw, Wave::kPulse}) {
    patch.wave = wave;
    voice.Silence();
    voice.NoteOn(96, 1.0f);  // 2093 Hz.
    Render(patch, 0.1f);
    const auto out = Render(patch, 0.5f);
    const float f0 = 440.0f * std::exp2(27.0f / 12.0f);
    // Harmonic 21 folds back to 48000 - 21 * f0; a naive edge leaves it at 1/21.
    EXPECT_LT(Tone(out, kRate - 21 * f0) / Tone(out, f0), 0.01f) << static_cast<int>(wave);
  }
}

TEST_F(VoiceTest, LastNoteWinsAndReleasingItReturnsToTheOneBefore) {
  const Patch patch = Plain();
  voice.NoteOn(57, 1.0f);
  voice.NoteOn(69, 1.0f);
  EXPECT_NEAR(Pitch(patch), 440.0f, 1.0f);
  voice.NoteOff(69);
  EXPECT_NEAR(Pitch(patch), 220.0f, 1.0f);
}

TEST_F(VoiceTest, ReleasingAnEarlierNoteLeavesTheCurrentOnePlaying) {
  const Patch patch = Plain();
  voice.NoteOn(57, 1.0f);
  voice.NoteOn(69, 1.0f);
  voice.NoteOff(57);
  EXPECT_NEAR(Pitch(patch), 440.0f, 1.0f);
  voice.NoteOff(69);
  Render(patch, 0.1f);
  EXPECT_TRUE(voice.idle());
}

TEST_F(VoiceTest, ANoteStruckTwiceNeedsOneRelease) {
  voice.NoteOn(69, 1.0f);
  voice.NoteOn(69, 1.0f);
  voice.NoteOff(69);
  Render(Plain(), 0.1f);
  EXPECT_TRUE(voice.idle());
}

TEST_F(VoiceTest, AllKeysHeldAtOnceIsFine) {
  for (int note = 0; note < 128; ++note) voice.NoteOn(note, 1.0f);
  for (int note = 0; note < 128; ++note) voice.NoteOn(note, 1.0f);
  for (int note = 127; note >= 0; --note) voice.NoteOff(note);
  Render(Plain(), 0.1f);
  EXPECT_TRUE(voice.idle());
}

TEST_F(VoiceTest, UnknownNoteOffIsIgnored) {
  voice.NoteOn(69, 1.0f);
  voice.NoteOff(70);
  Render(Plain(), 0.1f);
  EXPECT_FALSE(voice.idle());
}

TEST_F(VoiceTest, OverlappingNotesGlide) {
  Patch patch = Plain();
  patch.glide_s = 0.5f;
  voice.NoteOn(57, 1.0f);
  EXPECT_NEAR(Pitch(patch, 0.1f), 220.0f, 2.0f);  // The first note has nothing to glide from.
  voice.NoteOn(69, 1.0f);
  const float early = Pitch(patch, 0.05f);
  EXPECT_GT(early, 225.0f);
  EXPECT_LT(early, 400.0f);
  Render(patch, 0.5f);
  EXPECT_NEAR(Pitch(patch), 440.0f, 4.0f);
}

TEST_F(VoiceTest, SeparateNotesDoNotGlide) {
  Patch patch = Plain();
  patch.glide_s = 1.0f;
  voice.NoteOn(57, 1.0f);
  Render(patch, 0.1f);
  voice.NoteOff(57);
  voice.NoteOn(69, 1.0f);
  EXPECT_NEAR(Pitch(patch, 0.1f), 440.0f, 4.0f);
}

TEST_F(VoiceTest, SeparateNotesGlideWhenAskedTo) {
  Patch patch = Plain();
  patch.glide_s = 0.5f;
  voice.NoteOn(57, 1.0f, true);
  EXPECT_NEAR(Pitch(patch, 0.1f), 220.0f, 2.0f);  // Nothing to glide from.
  voice.NoteOff(57);
  Render(patch, 0.1f);
  ASSERT_TRUE(voice.idle());
  voice.NoteOn(69, 1.0f, true);
  const float early = Pitch(patch, 0.05f);
  EXPECT_GT(early, 215.0f);
  EXPECT_LT(early, 400.0f);
  Render(patch, 0.5f);
  EXPECT_NEAR(Pitch(patch), 440.0f, 4.0f);

  voice.Silence();  // As when the host starts again.
  voice.NoteOn(57, 1.0f, true);
  EXPECT_NEAR(Pitch(patch, 0.1f), 220.0f, 2.0f);
}

class RetriggerTest : public VoiceTest {
 protected:
  RetriggerTest() {
    patch.cutoff_hz = 200.0f;
    patch.resonance = 0.5f;
    patch.drive_db = 12.0f;
    patch.envelope.cutoff_octaves = 2.0f;
    patch.second_envelope.cutoff_octaves = 2.0f;
    patch.sub_level = 0.5f;
    patch.noise_level = 0.5f;
    patch.decay_s = 0.1f;
    patch.sustain = 0.5f;
  }
  std::vector<float> Strike(int note, bool retrigger = true) {
    voice.NoteOn(note, 1.0f, false, retrigger);
    return Render(patch, 0.05f);
  }
  // How far apart two are once the last note has gone.
  static float Apart(const std::vector<float>& a, const std::vector<float>& b) {
    float most = 0.0f;
    for (size_t i = kGone; i < a.size(); ++i) most = std::max(most, std::abs(a[i] - b[i]));
    return most;
  }

  static constexpr size_t kGone = 100;  // Just over 2 ms.
  Patch patch = Plain();
};

TEST_F(RetriggerTest, EveryNoteStartsAsIfFromSilence) {
  const auto first = Strike(33);
  for (bool on : {true, false}) {
    for (float gap : {-0.01f, 0.0f, 0.003f}) {  // Overlapping, touching and barely apart.
      voice.Silence();
      Render(patch, 0.01f);
      Strike(40);
      Render(patch, 0.0137f);
      if (gap >= 0.0f) voice.NoteOff(40);
      Render(patch, std::max(gap, 0.0f));
      const float apart = Apart(Strike(33, on), first);
      if (on) {
        EXPECT_EQ(apart, 0.0f) << gap;
      } else {
        EXPECT_GT(apart, 0.05f) << gap;
      }
    }
  }
}

TEST_F(RetriggerTest, AnAccentIsTheSameAfterAnyNote) {
  patch.by_velocity.cutoff_octaves = 3.0f;
  patch.by_wheel.resonance = 0.5f;
  voice.Wheel(0.6f);
  const auto first = Strike(33);
  for (float before : {0.1f, 0.6f}) {
    voice.Wheel(before);
    voice.NoteOn(33, before, false, true);
    Render(patch, 0.0637f);
    voice.Wheel(0.6f);
    EXPECT_EQ(Apart(Strike(33), first), 0.0f) << before;
  }
}

TEST_F(RetriggerTest, CuttingANoteShortDoesNotClick) {
  patch.level = 0.5f;
  patch.attack_s = 0.01f;
  patch.envelope = {};  // Dull, so that a click would stand out.
  auto out = Strike(33);
  const float usual = LargestStep(out);
  for (int i = 0; i < 40; ++i) {
    voice.NoteOn(33, 1.0f, false, true);
    const auto more = Render(patch, 0.0213f);
    out.insert(out.end(), more.begin(), more.end());
  }
  EXPECT_LT(LargestStep(out), usual + 0.02f);
}

TEST_F(RetriggerTest, ANoteTooShortToSoundStillLetsTheLastOneFade) {
  patch = Plain();
  patch.attack_s = 3.0f;  // So slow that the short note is still silent when let go.
  for (size_t held : {0, 48}) {
    voice.Silence();
    voice.NoteOn(33, 1.0f);
    auto out = Render(patch, 3.5f);
    // Cut it off where it is loud, which it is somewhere in each cycle.
    for (int i = 0; i < 1000 && std::abs(out.back()) < 0.3f; ++i) out.push_back(voice.Next(patch));
    ASSERT_GE(std::abs(out.back()), 0.3f);
    voice.NoteOff(33);
    voice.NoteOn(35, 1.0f, false, true);
    std::vector<float> tail{out.back()};
    for (size_t i = 0; i < kGone; ++i) {
      if (i == held) voice.NoteOff(35);
      tail.push_back(voice.Next(patch));
    }
    EXPECT_LT(LargestStep(tail), 0.02f) << held;
    EXPECT_EQ(tail.back(), 0.0f) << held;
  }
}

TEST_F(RetriggerTest, SilenceCutsTheFadeToo) {
  Strike(33);
  voice.NoteOn(35, 1.0f, false, true);
  voice.NoteOff(35);
  voice.Silence();
  EXPECT_EQ(voice.Next(patch), 0.0f);
}

TEST_F(RetriggerTest, LettingGoReturnsToTheEarlierNoteWithoutARestart) {
  patch.sustain = 0.1f;
  Strike(33);
  Strike(57);
  Render(patch, 0.2f);
  voice.NoteOff(57);
  EXPECT_LT(Peak(Render(patch, 0.1f)), 0.3f);
}

TEST_F(VoiceTest, LegatoDoesNotRestartTheEnvelope) {
  Patch patch = Plain();
  patch.decay_s = 0.05f;
  patch.sustain = 0.1f;
  voice.NoteOn(57, 1.0f);
  Render(patch, 0.2f);
  voice.NoteOn(69, 1.0f);
  EXPECT_LT(Peak(Render(patch, 0.1f)), 0.2f);
  // The control: the same note played detached does restart it.
  voice.NoteOff(69);
  voice.NoteOff(57);
  voice.NoteOn(69, 1.0f);
  EXPECT_GT(Peak(Render(patch, 0.1f)), 0.4f);
}

class PulseTest : public VoiceTest {
 protected:
  PulseTest() {
    patch.wave = Wave::kPulse;
    voice.NoteOn(45, 1.0f);  // 110 Hz.
  }

  // The part of the next `seconds` spent high.
  float Width(float seconds) {
    const auto out = Render(patch, seconds);
    return static_cast<float>(
               std::count_if(out.begin(), out.end(), [](float s) { return s > 0; })) /
           static_cast<float>(out.size());
  }

  Patch patch = Plain();
};

TEST_F(PulseTest, ByHandTheWidthStaysWhereItIsSet) {
  for (float width : {0.5f, 0.75f, 0.95f}) {
    patch.pulse_width = width;
    Render(patch, 0.1f);
    EXPECT_NEAR(Width(0.5f), width, 0.01f);
    EXPECT_NEAR(Width(0.5f), width, 0.01f);
  }
}

TEST_F(PulseTest, TheLfoSwingsItBothWaysAtItsRate) {
  patch.pulse_width = 0.7f;
  patch.lfo.pulse_width = 0.2f;
  patch.lfo_hz = 2.0f;
  Render(patch, 0.1f);
  std::vector<float> widths;
  for (int i = 0; i < 110; ++i) widths.push_back(Width(1.0f / 110.0f));
  EXPECT_NEAR(*std::min_element(widths.begin(), widths.end()), 0.5f, 0.03f);
  EXPECT_NEAR(*std::max_element(widths.begin(), widths.end()), 0.9f, 0.03f);
  // Two swings a second: half a second on, it is back where it was.
  for (size_t i = 0; i + 55 < widths.size(); ++i) EXPECT_NEAR(widths[i], widths[i + 55], 0.03f);
}

TEST_F(PulseTest, TheEnvelopeMovesItWithTheNote) {
  patch.pulse_width = 0.5f;
  patch.envelope.pulse_width = 0.4f;
  patch.decay_s = 0.5f;
  patch.sustain = 0.25f;
  EXPECT_GT(Width(0.05f), 0.8f);
  Render(patch, 1.0f);
  EXPECT_NEAR(Width(0.5f), 0.6f, 0.01f);
}

TEST_F(PulseTest, ItNeverClosesUp) {
  patch.pulse_width = 0.95f;
  patch.envelope.pulse_width = 0.45f;
  Render(patch, 0.1f);
  EXPECT_NEAR(Width(0.5f), 0.95f, 0.01f);
}

TEST_F(PulseTest, AnyWidthIsCentred) {
  // Uncentred, the narrowest pulse would average 0.7, and thump with each note.
  // The soft clipping after the filter still leans a little.
  for (float width : {0.5f, 0.75f, 0.95f}) {
    patch.pulse_width = width;
    Render(patch, 0.1f);
    const auto out = Render(patch, 0.5f);
    float sum = 0;
    for (float s : out) sum += s;
    EXPECT_LT(std::abs(sum / static_cast<float>(out.size())), 0.15f) << width;
  }
}

TEST_F(PulseTest, OtherWavesIgnoreIt) {
  for (Wave wave : {Wave::kSaw, Wave::kTriangle}) {
    Patch swept = Plain();
    swept.wave = wave;
    swept.pulse_width = 0.95f;
    swept.lfo.pulse_width = 0.2f;
    Patch still = Plain();
    still.wave = wave;
    Voice other;
    other.Prepare(kRate);
    other.NoteOn(45, 1.0f);
    voice.Silence();
    voice.NoteOn(45, 1.0f);
    for (int i = 0; i < 4800; ++i) ASSERT_EQ(voice.Next(swept), other.Next(still)) << i;
  }
}

TEST_F(VoiceTest, TheLfoMovesThePitchOfEveryWaveBothWays) {
  for (Wave wave : {Wave::kSaw, Wave::kPulse, Wave::kTriangle}) {
    Patch patch = Plain();
    patch.wave = wave;
    patch.lfo_hz = 1.0f;
    patch.lfo.tune_semitones = 2.0f;
    voice.Prepare(kRate);
    voice.NoteOn(81, 1.0f);  // 880 Hz.
    std::vector<float> pitches;
    for (int i = 0; i < 50; ++i) pitches.push_back(Pitch(patch, 0.02f));
    const auto [low, high] = std::minmax_element(pitches.begin(), pitches.end());
    EXPECT_NEAR(12 * std::log2(*high / 880.0f), 2.0f, 0.15f) << static_cast<int>(wave);
    EXPECT_NEAR(12 * std::log2(*low / 880.0f), -2.0f, 0.15f) << static_cast<int>(wave);
  }
}

TEST_F(VoiceTest, TheLfoMovesTheFilterOfEveryWave) {
  for (Wave wave : {Wave::kSaw, Wave::kPulse, Wave::kTriangle}) {
    const auto swing = [&](float octaves) {
      Patch patch = Plain();
      patch.wave = wave;
      patch.cutoff_hz = 440.0f;
      patch.lfo_hz = 1.0f;
      patch.lfo.cutoff_octaves = octaves;
      voice.Prepare(kRate);
      voice.NoteOn(69, 1.0f);
      Render(patch, 1.0f);
      std::vector<float> peaks;
      for (int i = 0; i < 20; ++i) peaks.push_back(Peak(Render(patch, 0.05f)));
      const auto [low, high] = std::minmax_element(peaks.begin(), peaks.end());
      return *high / *low;
    };
    EXPECT_NEAR(swing(0.0f), 1.0f, 0.05f) << static_cast<int>(wave);
    EXPECT_GT(swing(2.0f), 3.0f) << static_cast<int>(wave);
  }
}

TEST_F(VoiceTest, TheLfoStartsNotesInTune) {
  Patch patch = Plain();
  patch.lfo_hz = 0.1f;
  patch.lfo.tune_semitones = 2.0f;
  voice.NoteOn(69, 1.0f);
  EXPECT_NEAR(Pitch(patch, 0.1f), 440.0f, 3.0f);
}

TEST_F(VoiceTest, TuneAndTheEnvelopeAddUpOnThePitch) {
  Patch patch = Plain();
  patch.tune_semitones = 7.0f;
  patch.envelope.tune_semitones = -19.0f;
  voice.NoteOn(81, 1.0f);
  Render(patch, 0.1f);
  EXPECT_NEAR(Pitch(patch), 440.0f, 0.5f);
}

// Both envelopes held open, so that the pitch says where the second one is.
class SecondEnvelopeTest : public VoiceTest {
 protected:
  SecondEnvelopeTest() {
    patch.second = {.attack_s = 0.001f, .decay_s = 0.05f, .sustain = 0.0f, .release_s = 0.05f};
    patch.second_envelope.tune_semitones = 12.0f;
    patch.release_s = 5.0f;
  }
  // Over the next 50 ms.
  float Pitch() { return VoiceTest::Pitch(patch, 0.05f); }

  Patch patch = Plain();
};

TEST_F(SecondEnvelopeTest, ItDecaysWhileTheNoteHolds) {
  voice.NoteOn(69, 1.0f);
  EXPECT_GT(Pitch(), 470.0f);
  Render(patch, 0.3f);
  EXPECT_NEAR(Pitch(), 440.0f, 2.0f);
  EXPECT_GT(Peak(Render(patch, 0.1f)), 0.8f);
}

TEST_F(SecondEnvelopeTest, HasAReleaseOfItsOwn) {
  patch.second.sustain = 1.0f;
  voice.NoteOn(69, 1.0f);
  Render(patch, 0.1f);
  EXPECT_NEAR(Pitch(), 880.0f, 4.0f);
  voice.NoteOff(69);
  Render(patch, 0.3f);
  EXPECT_NEAR(Pitch(), 440.0f, 4.0f);
  voice.NoteOn(69, 1.0f);
  voice.ReleaseAll();
  Render(patch, 0.3f);
  EXPECT_NEAR(Pitch(), 440.0f, 4.0f);
}

TEST_F(SecondEnvelopeTest, StartsWithEachSeparateNoteAndCarriesOnThroughLegato) {
  voice.NoteOn(57, 1.0f);
  Render(patch, 0.3f);
  voice.NoteOn(69, 1.0f);
  EXPECT_NEAR(Pitch(), 440.0f, 2.0f);
  voice.ReleaseAll();
  voice.NoteOn(69, 1.0f);  // While the last still rings.
  EXPECT_GT(Pitch(), 470.0f);
}

// However the last one ended.
TEST_F(SecondEnvelopeTest, StartsFromNothingAfterSilence) {
  patch.second = {.attack_s = 0.2f, .decay_s = 1.0f, .sustain = 1.0f, .release_s = 5.0f};
  voice.NoteOn(69, 1.0f);
  const float first = Pitch();
  Render(patch, 1.0f);
  voice.Silence();
  voice.NoteOn(69, 1.0f);
  EXPECT_NEAR(Pitch(), first, 0.1f);
}

TEST_F(VoiceTest, VelocityMovesAControlByHowHardTheKeyIsStruck) {
  Patch patch = Plain();
  patch.by_velocity.tune_semitones = 12.0f;
  for (const auto& [velocity, hz] : {std::pair{1.0f, 440.0f}, {0.5f, 311.13f}, {0.25f, 261.63f}}) {
    voice.Silence();
    voice.NoteOn(57, velocity);
    EXPECT_NEAR(Pitch(patch), hz, 1.0f) << velocity;
  }
  voice.NoteOn(57, 1.0f);  // Legato, it glides to the new one.
  Render(patch, 0.1f);
  EXPECT_NEAR(Pitch(patch), 440.0f, 1.0f);
}

TEST_F(VoiceTest, TheWheelMovesAControlOfTheNoteThatPlays) {
  Patch patch = Plain();
  patch.by_wheel.tune_semitones = 12.0f;
  voice.NoteOn(57, 1.0f);
  EXPECT_NEAR(Pitch(patch), 220.0f, 1.0f);
  voice.Wheel(0.5f);
  Render(patch, 0.1f);
  EXPECT_NEAR(Pitch(patch), 311.13f, 1.0f);
  voice.Silence();  // Nobody moved the wheel.
  voice.NoteOn(57, 1.0f);
  EXPECT_NEAR(Pitch(patch, 0.05f), 311.13f, 1.0f);
}

TEST_F(VoiceTest, ResonanceAndLevelCanBeRouted) {
  // How much louder the note settles when the envelope moves a control.
  const auto change = [&](Patch patch, Depths depths) {
    const auto peak = [&](const Depths& by_envelope) {
      patch.envelope = by_envelope;
      voice.Prepare(kRate);
      voice.NoteOn(69, 1.0f);
      Render(patch, 0.5f);
      return Peak(Render(patch, 0.1f));
    };
    return peak(depths) / peak({});
  };
  Patch patch = Plain();
  patch.level = 0.5f;
  EXPECT_NEAR(change(patch, {.level_db = -20.0f}), 0.1f, 0.001f);
  EXPECT_NEAR(change(patch, {.level_db = 60.0f}), 2.0f, 0.01f);  // Full, and no further.
  patch.wave = Wave::kTriangle;
  patch.cutoff_hz = 440.0f;
  EXPECT_GT(change(patch, {.resonance = 0.9f}), 1.5f);
}

TEST_F(VoiceTest, OneSourceMovesSeveralControlsAtOnce) {
  Patch patch = Plain();
  patch.wave = Wave::kPulse;
  patch.envelope = {.tune_semitones = 12.0f, .pulse_width = 0.25f, .level_db = -20.0f};
  voice.NoteOn(57, 1.0f);
  Render(patch, 0.1f);
  EXPECT_NEAR(Pitch(patch), 440.0f, 0.5f);
  const auto out = Render(patch, 0.5f);
  const auto high = std::count_if(out.begin(), out.end(), [](float s) { return s > 0; });
  EXPECT_NEAR(static_cast<float>(high) / static_cast<float>(out.size()), 0.75f, 0.02f);
  EXPECT_LT(Peak(out), 0.1f);
}

TEST_F(VoiceTest, EverythingRoutedFullyStaysBounded) {
  for (float sign : {-1.0f, 1.0f}) {
    Patch patch;
    patch.wave = Wave::kPulse;
    patch.level = 1.0f;
    patch.lfo_hz = 20.0f;
    patch.lfo = patch.envelope = patch.second_envelope = patch.by_velocity =
        patch.by_wheel = {24.0f * sign, 0.45f * sign, 10.0f * sign, sign, 60.0f * sign, sign, sign};
    voice.Prepare(kRate);
    voice.Wheel(1.0f);
    voice.NoteOn(127, 1.0f);
    for (float s : Render(patch, 1.0f)) {
      ASSERT_TRUE(std::isfinite(s));
      ASSERT_LE(std::abs(s), 1.0f);
    }
  }
}

TEST_F(VoiceTest, TheSlowestLfoKeepsTimeAtAnySampleRate) {
  Patch patch;
  patch.lfo_hz = 0.05f;
  for (int rate : {44100, 48000, 96000, 192000}) {
    Voice fresh;
    fresh.Prepare(static_cast<float>(rate));
    int samples = 0;
    float before = 0;
    do {
      before = fresh.lfo_phase();
      fresh.Next(patch);
      ++samples;
    } while (fresh.lfo_phase() >= before && samples < 30 * rate);
    EXPECT_NEAR(samples, 20 * rate, 1) << rate;
  }
}

class SubTest : public VoiceTest {
 protected:
  SubTest() {
    patch.wave = Wave::kTriangle;
    patch.sub_level = 1.0f;
  }

  // One second of A3, once it has settled.
  std::vector<float> Note() {
    voice.Prepare(kRate);
    voice.NoteOn(57, 1.0f);
    Render(patch, 0.1f);
    return Render(patch, 1.0f);
  }

  Patch patch = Plain();
};

TEST_F(SubTest, PlaysOneOrTwoOctavesDown) {
  for (Wave wave : {Wave::kPulse, Wave::kTriangle, Wave::kSine}) {
    patch.sub_wave = wave;
    patch.sub_octave = 1;
    auto out = Note();
    EXPECT_GT(Tone(out, 110.0f), 0.2f) << static_cast<int>(wave);
    EXPECT_LT(Tone(out, 55.0f), 0.001f) << static_cast<int>(wave);
    patch.sub_octave = 2;
    out = Note();
    EXPECT_GT(Tone(out, 55.0f), 0.2f) << static_cast<int>(wave);
  }
}

TEST_F(SubTest, HasTheShapeItIsSetTo) {
  // Far below the note, the filter leaves it too quiet for the output to bend,
  // and takes nine times as much off the third harmonic as off the first.
  patch.cutoff_hz = 20.0f;
  const auto third = [&](Wave wave) {
    patch.sub_wave = wave;
    const auto out = Note();
    return 9 * Tone(out, 330.0f) / Tone(out, 110.0f);
  };
  EXPECT_NEAR(third(Wave::kPulse), 1.0f / 3, 0.02f);
  EXPECT_NEAR(third(Wave::kTriangle), 1.0f / 9, 0.02f);
  EXPECT_NEAR(third(Wave::kSine), 0.0f, 0.005f);
}

TEST_F(SubTest, FollowsThePitch) {
  patch.tune_semitones = 5.0f;
  voice.Bend(2.0f);
  EXPECT_GT(Tone(Note(), 110.0f * std::exp2(7.0f / 12.0f)), 0.2f);
}

TEST_F(SubTest, EveryNoteStartsTheSame) {
  const auto note = [&](float seconds) {
    voice.Silence();
    voice.NoteOn(57, 1.0f);
    return Render(patch, seconds);
  };
  const auto first = note(0.1234f);
  EXPECT_EQ(note(0.1234f), first);
}

TEST_F(SubTest, TurnedDownItLeavesTheSoundAlone) {
  patch.sub_level = 0.0f;
  const auto before = Note();
  EXPECT_LT(Tone(before, 110.0f), 1e-4f);
  patch.sub_wave = Wave::kSine;
  patch.sub_octave = 2;
  EXPECT_EQ(Note(), before);
}

TEST_F(SubTest, TheLevelCanBeRouted) {
  patch.sub_level = 0.0f;
  patch.envelope.sub_level = 1.0f;
  EXPECT_GT(Tone(Note(), 110.0f), 0.2f);
  patch.sub_level = 1.0f;
  patch.envelope.sub_level = -1.0f;
  EXPECT_LT(Tone(Note(), 110.0f), 1e-3f);
  patch.envelope.sub_level = -0.5f;
  const float half = Tone(Note(), 110.0f);
  patch.sub_level = 0.0f;  // Never below nothing, which would bring it back.
  EXPECT_GT(half, 0.1f);
  EXPECT_LT(Tone(Note(), 110.0f), 1e-3f);
}

class NoiseTest : public VoiceTest {
 protected:
  // Half a second of A3, once it has settled.
  std::vector<float> Note(const Patch& patch) {
    voice.Prepare(rate);
    voice.NoteOn(57, 1.0f);
    Render(patch, 0.1f);
    return Render(patch, 0.5f);
  }
  // Only the noise: the rest plays the same without it.
  std::vector<float> Noise(Patch patch) {
    auto out = Note(patch);
    patch.noise_level = 0.0f;
    patch.lfo.noise_level = patch.envelope.noise_level = 0.0f;
    const auto rest = Note(patch);
    for (size_t i = 0; i < out.size(); ++i) out[i] -= rest[i];
    return out;
  }
  static float Rms(const std::vector<float>& sound) {
    float sum = 0.0f;
    for (float sample : sound) sum += sample * sample;
    return std::sqrt(sum / static_cast<float>(sound.size()));
  }
  NoiseTest() { patch.wave = Wave::kSaw; }

  float rate = kRate;
  Patch patch = Plain();
};

TEST_F(NoiseTest, AllTheWayUpItIsAsLoudAsTheOscillator) {
  const float saw = Rms(Note(patch));
  patch.noise_level = 1.0f;
  // Less what the soft clipping takes from the two together.
  const float full = Rms(Noise(patch));
  EXPECT_NEAR(full, saw, 0.3f * saw);
  patch.noise_level = 0.5f;
  EXPECT_NEAR(Rms(Noise(patch)), 0.5f * full, 0.05f * full);
}

TEST_F(NoiseTest, TheFilterShapesIt) {
  patch.noise_level = 1.0f;
  const float open = Rms(Noise(patch));
  patch.cutoff_hz = 500.0f;
  EXPECT_LT(Rms(Noise(patch)), 0.3f * open);
}

TEST_F(NoiseTest, TheLevelCanBeRouted) {
  patch.noise_level = 1.0f;
  const float full = Rms(Noise(patch));
  patch.noise_level = 0.0f;
  patch.envelope.noise_level = 1.0f;
  EXPECT_NEAR(Rms(Noise(patch)), full, 0.01f * full);
  patch.noise_level = 1.0f;  // And no further.
  EXPECT_NEAR(Rms(Noise(patch)), full, 0.01f * full);
  patch.noise_level = 0.0f;  // Nor below nothing, which would bring it back.
  patch.envelope.noise_level = -1.0f;
  EXPECT_LT(Rms(Noise(patch)), 1e-6f);
}

// A host can change the rate of one that is already playing.
TEST_F(NoiseTest, ItIsAsLoudAtAnySampleRate) {
  patch.noise_level = 0.1f;
  patch.cutoff_hz = 2000.0f;
  const float usual = Rms(Noise(patch));
  ASSERT_GT(usual, 0.001f);
  for (float each : {44100.0f, 96000.0f, 192000.0f, kRate}) {
    rate = each;
    EXPECT_NEAR(Rms(Noise(patch)), usual, 0.1f * usual) << rate;
  }
}

class UnisonTest : public VoiceTest {
 protected:
  UnisonTest() {
    patch.wave = Wave::kSaw;
    patch.unison = 7;
    patch.detune_cents = 50.0f;
    patch.level = 0.2f;
    voice.NoteOn(69, 1.0f);
  }
  // How much there is so far from the note.
  float At(float cents, float note = 440.0f) {
    Voice copy = voice;
    std::vector<float> out(static_cast<size_t>(kRate));
    for (float& sample : out) sample = copy.Next(patch);
    return Tone(out, note * std::exp2(cents / 1200.0f));
  }

  Patch patch = Plain();
};

TEST_F(UnisonTest, ItSpreadsTheNoteAsFarAsDetuneSays) {
  Render(patch, 0.1f);
  for (float side : {-50.0f, 50.0f}) EXPECT_GT(At(side), 0.02f) << side;
  patch.detune_cents = 20.0f;  // Turned while the note sounds.
  Render(patch, 0.1f);
  for (float side : {-50.0f, 50.0f}) EXPECT_LT(At(side), 0.002f) << side;
  patch.unison = 1;
  Render(patch, 0.1f);
  EXPECT_LT(At(20.0f), 0.002f);
  EXPECT_GT(At(0.0f), 0.05f);
}

TEST_F(UnisonTest, TheSubStaysOneTone) {
  patch.sub_level = 1.0f;
  Render(patch, 0.1f);
  const float with = At(0.0f, 220.0f);
  patch.unison = 1;
  Render(patch, 0.1f);
  EXPECT_NEAR(with, At(0.0f, 220.0f), 0.1f * with);
}

TEST_F(UnisonTest, ItRestartsWithARetriggeredNote) {
  voice.Silence();
  voice.NoteOn(45, 1.0f, false, true);
  const auto first = Render(patch, 0.1f);
  Render(patch, 0.0123f);
  voice.NoteOff(45);
  Render(patch, 0.1f);
  voice.NoteOn(45, 1.0f, false, true);
  EXPECT_EQ(Render(patch, 0.1f), first);
}

TEST_F(VoiceTest, NoLfoShapeClicks) {
  // A slow triangle through an open filter: any step in it is the LFO's.
  Patch patch = Plain();
  patch.wave = Wave::kTriangle;
  patch.lfo_hz = 20.0f;
  patch.lfo.level_db = -30.0f;
  const auto step = [&](LfoShape shape) {
    patch.lfo_shape = shape;
    voice.Silence();
    voice.NoteOn(33, 1.0f);
    return LargestStep(Render(patch, 2.0f));
  };
  const float triangle = step(LfoShape::kTriangle);
  for (LfoShape shape : {LfoShape::kSquare, LfoShape::kSawUp, LfoShape::kSawDown, LfoShape::kRandom,
                         LfoShape::kSmooth, LfoShape::kPerlin, LfoShape::kWalk, LfoShape::kCoin})
    EXPECT_LT(step(shape), triangle + 0.04f) << static_cast<int>(shape);
}

TEST_F(VoiceTest, TheLfoRunsBetweenNotes) {
  Patch patch = Plain();
  patch.lfo_hz = 2.0f;
  const float start = voice.lfo_phase();
  Render(patch, 0.125f);
  EXPECT_TRUE(voice.idle());
  EXPECT_NEAR(voice.lfo_phase(), start + 0.25f, 0.001f);
  for (int i = 0; i < 48000; ++i) {
    voice.Next(patch);
    ASSERT_GE(voice.lfo_phase(), 0.0f);
    ASSERT_LT(voice.lfo_phase(), 1.0f);
  }
}

TEST_F(VoiceTest, PitchBendMovesThePitch) {
  voice.NoteOn(69, 1.0f);
  voice.Bend(2.0f);
  EXPECT_NEAR(Pitch(Plain()), 493.88f, 1.0f);
}

TEST_F(VoiceTest, VelocityScalesLoudness) {
  voice.NoteOn(69, 1.0f);
  const float loud = Peak(Render(Plain(), 0.2f));
  voice.Silence();
  voice.NoteOn(69, 0.5f);
  EXPECT_NEAR(Peak(Render(Plain(), 0.2f)), loud / 2, 0.02f);
}

TEST_F(VoiceTest, OutputNeverExceedsTheLevel) {
  Patch patch = Plain();
  patch.level = 0.5f;
  patch.resonance = 1.0f;
  patch.envelope.cutoff_octaves = 6.0f;
  patch.decay_s = 0.5f;
  patch.sustain = 0.0f;
  for (FilterType type : kFilterTypes) {
    for (FilterSlope slope : kFilterSlopes) {
      patch.filter_type = type;
      patch.filter_slope = slope;
      for (int note : {0, 36, 60, 127}) {
        for (float cutoff : {20.0f, 400.0f, 20000.0f}) {
          patch.cutoff_hz = cutoff;
          patch.drive_db = note == 36 ? 24.0f : 0.0f;
          voice.Silence();
          voice.NoteOn(note, 1.0f);
          for (float sample : Render(patch, 0.3f)) {
            ASSERT_TRUE(std::isfinite(sample));
            ASSERT_LE(std::abs(sample), 0.5f);
          }
        }
      }
    }
  }
}

TEST_F(VoiceTest, WorksAtEverySampleRate) {
  for (float rate : {8000.0f, 44100.0f, 96000.0f, 192000.0f}) {
    voice.Prepare(rate);
    voice.NoteOn(60, 1.0f);
    float peak = 0;
    for (int i = 0; i < static_cast<int>(rate / 10); ++i) {
      const float sample = voice.Next(Plain());
      ASSERT_TRUE(std::isfinite(sample));
      peak = std::max(peak, std::abs(sample));
    }
    EXPECT_GT(peak, 0.3f) << rate;
  }
}

// As with its loudness: the last key struck says how hard.
TEST_F(VoiceTest, ANoteGoneBackToKeepsTheLastVelocity) {
  Patch patch = Plain();
  patch.by_velocity.level_db = -40.0f;
  const auto loudest = [&] {
    Render(patch, 0.2f);  // Until it settles.
    return std::ranges::max(Render(patch, 0.2f));
  };
  voice.NoteOn(45, 0.25f);
  const float soft = loudest();
  voice.NoteOn(57, 1.0f);
  const float hard = loudest();
  voice.NoteOff(57);
  EXPECT_NEAR(loudest(), hard, 0.2f * hard);
  EXPECT_GT(soft, 2.0f * hard);
}

TEST_F(VoiceTest, JumpingAControlDoesNotClick) {
  Patch low = Plain();
  low.wave = Wave::kTriangle;
  low.cutoff_hz = 100.0f;
  const auto step = [&](auto change) {
    // A click depends on where in the cycle the jump lands, so try eight places.
    float largest = 0;
    for (int eighth = 0; eighth < 8; ++eighth) {
      Patch patch = low;
      voice.Silence();
      voice.Wheel(0.0f);
      voice.NoteOn(45, 1.0f);
      auto across = Render(patch, 0.2f + static_cast<float>(eighth) / (8 * 110.0f));
      across.erase(across.begin(), across.end() - 1);  // The jump is right after this sample.
      change(patch);
      const auto after = Render(patch, 0.005f);
      across.insert(across.end(), after.begin(), after.end());
      largest = std::max(largest, LargestStep(across));
    }
    return largest;
  };
  const float steady = step([](Patch&) {});
  EXPECT_LT(step([](Patch& p) { p.level = 0.0f; }), steady + 0.01f);
  EXPECT_LT(step([](Patch& p) { p.resonance = 1.0f; }), steady + 0.01f);
  EXPECT_LT(step([](Patch& p) { p.lfo.tune_semitones = 2.0f; }), steady + 0.01f);
  EXPECT_LT(step([](Patch& p) { p.lfo.cutoff_octaves = 4.0f; }), steady + 0.01f);
  EXPECT_LT(step([](Patch& p) { p.lfo.level_db = -40.0f; }), steady + 0.01f);
  EXPECT_LT(step([](Patch& p) { p.envelope.resonance = 0.7f; }), steady + 0.01f);
  EXPECT_LT(step([](Patch& p) { p.envelope.sub_level = 1.0f; }), steady + 0.01f);
  EXPECT_LT(step([](Patch& p) { p.second_envelope.level_db = -40.0f; }), steady + 0.01f);
  EXPECT_LT(step([](Patch& p) { p.unison = 7; }), steady + 0.01f);
  EXPECT_LT(step([](Patch& p) { p.cutoff_hz = 6400.0f; }), steady + 0.03f);
  EXPECT_LT(step([](Patch& p) { p.envelope.cutoff_octaves = 6.0f; }), steady + 0.03f);

  low.by_wheel.level_db = -40.0f;
  EXPECT_LT(step([&](Patch&) { voice.Wheel(1.0f); }), steady + 0.01f);
  low.by_wheel = {};
  low.by_velocity.level_db = -40.0f;
  const float struck = step([](Patch&) {});
  EXPECT_LT(step([&](Patch&) { voice.NoteOn(45, 0.2f); }), struck + 0.01f);
  low.by_velocity = {};

  low.drive_db = 24.0f;  // The driven wave is steeper by itself.
  const float driven = step([](Patch&) {});
  low.drive_db = 0.0f;
  EXPECT_LT(step([](Patch& p) { p.drive_db = 24.0f; }), driven + 0.01f);
  for (FilterType type : kFilterTypes)
    EXPECT_LT(step([=](Patch& p) { p.filter_type = type; }), steady + 0.01f);
  for (FilterSlope slope : kFilterSlopes)
    EXPECT_LT(step([=](Patch& p) { p.filter_slope = slope; }), steady + 0.01f);

  low.cutoff_hz = 20000.0f;  // Where the filter can't hide it.
  low.sub_wave = Wave::kTriangle;
  const float open = step([](Patch&) {});
  EXPECT_LT(step([](Patch& p) { p.sub_level = 1.0f; }), open + 0.02f);
  low.sub_level = 1.0f;
  EXPECT_LT(step([](Patch& p) { p.sub_octave = 2; }), step([](Patch&) {}) + 0.001f);
}

TEST_F(VoiceTest, CutoffDarkensTheNoteAndSweepOpensItAgain) {
  const auto harmonic = [&](float cutoff, float sweep) {
    Patch patch = Plain();
    patch.cutoff_hz = cutoff;
    patch.envelope.cutoff_octaves = sweep;
    voice.Silence();
    voice.NoteOn(45, 1.0f);
    Render(patch, 0.1f);
    return Tone(Render(patch, 0.5f), 1100.0f);  // The tenth of 110 Hz.
  };
  const float open = harmonic(20000.0f, 0.0f);
  EXPECT_LT(harmonic(150.0f, 0.0f), open / 10);
  EXPECT_GT(harmonic(150.0f, 6.0f), open / 2);
}

TEST_F(VoiceTest, TheFilterKeepsWhatItsTypeAndSlopeSay) {
  const auto tone = [&](FilterType type, FilterSlope slope, float cutoff, float hz) {
    Patch patch = Plain();
    patch.wave = Wave::kSaw;
    patch.cutoff_hz = cutoff;
    patch.filter_type = type;
    patch.filter_slope = slope;
    voice.Silence();
    voice.NoteOn(45, 1.0f);
    Render(patch, 0.1f);
    return Tone(Render(patch, 0.5f), hz);
  };
  // The note, its eighth harmonic at the cutoff, and its 32nd.
  const auto harmonics = [&](FilterType type) {
    const auto at = [&](float hz) { return tone(type, FilterSlope::k12, 880.0f, hz); };
    return std::array{at(110.0f), at(880.0f), at(3520.0f)};
  };
  const auto low = harmonics(FilterType::kLowPass);
  const auto high = harmonics(FilterType::kHighPass);
  const auto band = harmonics(FilterType::kBandPass);
  const auto notch = harmonics(FilterType::kNotch);
  EXPECT_LT(high[0], low[0] / 10);
  EXPECT_GT(high[2], low[2] * 5);
  EXPECT_LT(band[0], low[0] / 2);
  EXPECT_LT(band[2], high[2] / 2);
  EXPECT_GT(notch[0], low[0] / 2);
  EXPECT_GT(notch[2], high[2] / 2);
  EXPECT_LT(notch[1], low[1] / 5);

  // Well below the note, where it is too quiet for the output to bend.
  const auto left = [&](FilterSlope slope) {
    return tone(FilterType::kLowPass, slope, 27.5f, 110.0f);
  };
  EXPECT_LT(left(FilterSlope::k24), left(FilterSlope::k12) / 10);
  EXPECT_LT(left(FilterSlope::k48), left(FilterSlope::k24) / 100);
}

TEST_F(VoiceTest, KeyTrackingMovesTheCutoffWithTheNote) {
  Patch patch = Plain();
  patch.wave = Wave::kSaw;
  // The eighth harmonic against the note, with the cutoff between them at middle C.
  patch.cutoff_hz = 1000.0f;
  const auto brightness = [&](int note, float track) {
    patch.key_track = track;
    voice.Silence();
    voice.NoteOn(note, 1.0f);
    Render(patch, 0.1f);
    const auto out = Render(patch, 0.5f);
    const float hz = 440.0f * std::exp2(static_cast<float>(note - 69) / 12.0f);
    return Tone(out, 8 * hz) / Tone(out, hz);
  };
  EXPECT_LT(brightness(72, 0.0f), brightness(48, 0.0f) / 4);
  EXPECT_NEAR(brightness(72, 1.0f) / brightness(48, 1.0f), 1.0f, 0.1f);
  const float half = brightness(72, 0.5f) / brightness(48, 0.5f);
  EXPECT_GT(half, 0.2f);  // An octave short, at 12 dB: a quarter.
  EXPECT_LT(half, 0.4f);
  EXPECT_EQ(brightness(60, 1.0f), brightness(60, 0.0f));  // It turns about middle C.
}

TEST_F(VoiceTest, ADrivenTrackedNoteStartsLikeTheFirst) {
  Patch patch = Plain();
  patch.wave = Wave::kPulse;
  patch.pulse_width = 0.95f;
  patch.cutoff_hz = 400.0f;
  patch.key_track = 1.0f;
  patch.drive_db = 24.0f;
  Voice fresh;
  fresh.Prepare(kRate);
  fresh.NoteOn(96, 1.0f);
  std::vector<float> first(480);
  for (float& sample : first) sample = fresh.Next(patch);

  Patch other = patch;  // Leaves an offset and other settings behind.
  other.key_track = 0.5f;
  voice.NoteOn(45, 1.0f);
  Render(other, 0.2f);
  voice.ReleaseAll();
  Render(other, 0.2f);
  ASSERT_TRUE(voice.idle());
  voice.NoteOn(96, 1.0f);
  EXPECT_EQ(Render(patch, 0.01f), first);
}

TEST_F(VoiceTest, KeyTrackingFadesInWhenTurnedUp) {
  Patch patch = Plain();
  patch.wave = Wave::kTriangle;
  patch.cutoff_hz = 200.0f;
  voice.NoteOn(96, 1.0f);  // Three octaves up, where a jump of the cutoff is loud.
  Render(patch, 0.1f);
  patch.key_track = 1.0f;
  const float at_once = Peak(Render(patch, 0.001f));
  Render(patch, 0.1f);
  EXPECT_LT(at_once, Peak(Render(patch, 0.01f)) / 4);
}

TEST_F(VoiceTest, DriveThickensAQuietFilteredNote) {
  Patch patch = Plain();
  patch.wave = Wave::kTriangle;
  patch.cutoff_hz = 110.0f;
  const auto third = [&](float drive_db) {
    patch.drive_db = drive_db;
    voice.Silence();
    voice.NoteOn(45, 1.0f);
    Render(patch, 0.1f);
    const auto out = Render(patch, 0.5f);
    return Tone(out, 330.0f) / Tone(out, 110.0f);
  };
  EXPECT_GT(third(24.0f), third(0.0f) + 0.1f);
}

TEST_F(VoiceTest, ALongGlideArrivesInTuneAtHighSampleRates) {
  Patch patch = Plain();
  patch.glide_s = 1.0f;
  voice.Prepare(4 * kRate);
  voice.NoteOn(57, 1.0f);
  Render(patch, 0.1f);
  voice.NoteOn(69, 1.0f);
  Render(patch, 16.0f);
  EXPECT_NEAR(4 * Pitch(patch, 2.0f), 440.0f, 0.2f);
}

TEST_F(VoiceTest, ReleaseAllFadesAndSilenceStopsDead) {
  Patch patch = Plain();
  patch.release_s = 0.1f;
  voice.NoteOn(57, 1.0f);
  voice.NoteOn(69, 1.0f);
  Render(patch, 0.1f);
  voice.ReleaseAll();
  EXPECT_GT(Peak(Render(patch, 0.01f)), 0.2f);
  Render(patch, 0.15f);
  EXPECT_TRUE(voice.idle());

  voice.NoteOn(57, 1.0f);
  Render(patch, 0.1f);
  voice.Silence();
  EXPECT_EQ(Peak(Render(patch, 0.1f)), 0.0f);
}

}  // namespace
}  // namespace moono
