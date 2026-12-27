#include "domains/media/apps/moono/voice.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

namespace moono {
namespace {

constexpr float kRate = 48000.0f;

// An even pulse, the filter wide open and a square envelope: what comes out is the oscillator.
Patch Plain() {
  Patch patch;
  patch.pulse_width = 0.5f;
  patch.cutoff_hz = 20000.0f;
  patch.resonance = 0.0f;
  patch.lfo = patch.envelope = {};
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

float Peak(const std::vector<float>& samples) {
  float peak = 0;
  for (float s : samples) peak = std::max(peak, std::abs(s));
  return peak;
}

float LargestStep(const std::vector<float>& samples) {
  float step = 0;
  for (size_t i = 1; i < samples.size(); ++i)
    step = std::max(step, std::abs(samples[i] - samples[i - 1]));
  return step;
}

// Amplitude of the component at `hz`, through a Hann window.
float Tone(const std::vector<float>& samples, float hz) {
  double re = 0, im = 0, total = 0;
  for (size_t i = 0; i < samples.size(); ++i) {
    const double t = static_cast<double>(i);
    const double window =
        0.5 - 0.5 * std::cos(2 * std::numbers::pi * t / static_cast<double>(samples.size()));
    const double angle = 2 * std::numbers::pi * hz * t / kRate;
    re += window * samples[i] * std::cos(angle);
    im += window * samples[i] * std::sin(angle);
    total += window;
  }
  return static_cast<float>(2 * std::hypot(re, im) / total);
}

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
    patch.lfo =
        patch.envelope = {24.0f * sign, 0.45f * sign, 10.0f * sign, sign, 60.0f * sign, sign};
    voice.Prepare(kRate);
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

// The band-limited steps come out the same as smoothing the ideal wave with a
// triangle two samples wide, so that is the reference, taken 64 times a sample.
TEST(OscillatorTest, MatchesTheIdealWaveHoweverFastTheWidthMoves) {
  constexpr int kSamples = 24000;
  constexpr int kFine = 64;
  struct Case {
    Wave wave;
    float hz;
    float lfo_hz;
    float depth;
  };
  for (const Case& c :
       {Case{Wave::kPulse, 27.5f, 20.0f, 0.45f},  // Width outruns phase.
        Case{Wave::kPulse, 27.5f, 0.6f, 0.2f}, Case{Wave::kPulse, 2093.0f, 20.0f, 0.45f},
        Case{Wave::kPulse, 440.0f, 0.0f, 0.0f}, Case{Wave::kSaw, 2093.0f, 0.0f, 0.0f}}) {
    const float increment = c.hz / kRate;
    std::vector<float> widths;
    for (int n = 0; n <= kSamples; ++n) {
      const double cycle = std::fmod(n * static_cast<double>(c.lfo_hz) / kRate + 0.25, 1.0);
      const auto swing = static_cast<float>(1.0 - 4.0 * std::abs(cycle - 0.5));
      widths.push_back(std::clamp(0.7f + c.depth * swing, 0.5f, 0.95f));
    }
    const auto ideal = [&](double t) {
      const auto n = static_cast<size_t>(t);
      const double width = std::lerp(widths[n], widths[n + 1], t - static_cast<double>(n));
      const double phase = std::fmod(t * increment, 1.0);
      if (c.wave == Wave::kSaw) return 2 * phase - 1;
      return (phase < width ? 1.0 : -1.0) - (2 * width - 1);
    };
    Oscillator oscillator;
    double worst = 0;
    for (int n = 1; n < kSamples; ++n) {
      const float out = oscillator.Next(c.wave, increment, widths[static_cast<size_t>(n)]);
      const int at = n - 1;
      if (at < 2) continue;
      double smooth = 0;
      for (int i = -kFine; i < kFine; ++i) {
        const double offset = (i + 0.5) / kFine;
        smooth += ideal(at + offset) * (1 - std::abs(offset)) / kFine;
      }
      worst = std::max(worst, std::abs(out - smooth));
    }
    EXPECT_LT(worst, 0.03) << c.hz << " Hz, LFO " << c.lfo_hz;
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

class LfoTest : public ::testing::Test {
 protected:
  LfoTest() { patch.lfo_hz = 2.0f; }

  std::vector<float> Cycles(int count) {
    std::vector<float> out(static_cast<size_t>(count * kCycle));
    for (float& sample : out) sample = lfo.Next(patch, kRate, 0.02f);
    return out;
  }

  static constexpr int kCycle = 24000;
  Patch patch;
  Lfo lfo;
};

TEST_F(LfoTest, EachShapeSwingsFullyBothWays) {
  const auto at = [&](LfoShape shape) {
    patch.lfo_shape = shape;
    lfo = {};
    const auto out = Cycles(2);
    std::vector<float> points;  // Just into each quarter of the second cycle.
    for (int quarter = 0; quarter < 4; ++quarter)
      points.push_back(out[static_cast<size_t>(kCycle + quarter * kCycle / 4 + 600)]);
    return points;
  };
  const auto expect = [](const std::vector<float>& points, const std::vector<float>& wanted) {
    for (size_t i = 0; i < 4; ++i) EXPECT_NEAR(points[i], wanted[i], 0.001f) << i;
  };
  expect(at(LfoShape::kTriangle), {0.1f, 0.9f, -0.1f, -0.9f});
  expect(at(LfoShape::kSquare), {1.0f, 1.0f, -1.0f, -1.0f});
  expect(at(LfoShape::kSawUp), {-0.95f, -0.45f, 0.05f, 0.55f});
  expect(at(LfoShape::kSawDown), {0.95f, 0.45f, -0.05f, -0.55f});
}

TEST_F(LfoTest, RandomHoldsANewLevelEachCycle) {
  patch.lfo_shape = LfoShape::kRandom;
  const auto out = Cycles(400);
  std::vector<float> levels;
  for (size_t cycle = 0; cycle < 400; ++cycle) {
    const auto start = out.begin() + static_cast<std::ptrdiff_t>(cycle * kCycle);
    levels.push_back(start[1000]);
    ASSERT_NEAR(start[kCycle - 2], levels.back(), 1e-4f) << cycle;
    ASSERT_LE(std::abs(levels.back()), 1.0f);
    if (cycle > 0) {
      ASSERT_NE(levels[cycle], levels[cycle - 1]);
    }
  }
  // Evenly spread, with no level hinting at the next.
  std::vector<int> bins(4);
  double together = 0;
  for (size_t i = 0; i < levels.size(); ++i) {
    ++bins[static_cast<size_t>(std::clamp((levels[i] + 1) * 2, 0.0f, 3.0f))];
    if (i > 0) together += static_cast<double>(levels[i] * levels[i - 1]);
  }
  for (int count : bins) EXPECT_NEAR(count, 100, 35);
  EXPECT_NEAR(together / 400, 0.0, 0.06);
}

// So a bounce comes out the same twice.
TEST_F(LfoTest, RandomIsTheSameEachTime) {
  patch.lfo_shape = LfoShape::kRandom;
  const auto first = Cycles(8);
  lfo = {};
  EXPECT_EQ(Cycles(8), first);
}

TEST_F(LfoTest, NoShapeJumps) {
  patch.lfo_hz = 20.0f;
  std::vector<float> out;
  for (int round = 0; round < 40; ++round) {
    for (LfoShape shape : {LfoShape::kTriangle, LfoShape::kSquare, LfoShape::kSawUp,
                           LfoShape::kSawDown, LfoShape::kRandom}) {
      patch.lfo_shape = shape;
      for (int i = 0; i < 1700; ++i) out.push_back(lfo.Next(patch, kRate, 0.02f));
    }
  }
  EXPECT_LT(LargestStep(out), 0.05f);  // A fiftieth of the way, for the largest jump there is.
  EXPECT_LE(Peak(out), 1.0f);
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
  for (LfoShape shape :
       {LfoShape::kSquare, LfoShape::kSawUp, LfoShape::kSawDown, LfoShape::kRandom})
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
  for (int note : {0, 36, 60, 127}) {
    for (float cutoff : {20.0f, 400.0f, 20000.0f}) {
      patch.cutoff_hz = cutoff;
      voice.Silence();
      voice.NoteOn(note, 1.0f);
      for (float sample : Render(patch, 0.3f)) {
        ASSERT_TRUE(std::isfinite(sample));
        ASSERT_LE(std::abs(sample), 0.5f);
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
  EXPECT_LT(step([](Patch& p) { p.cutoff_hz = 6400.0f; }), steady + 0.03f);
  EXPECT_LT(step([](Patch& p) { p.envelope.cutoff_octaves = 6.0f; }), steady + 0.03f);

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

TEST(EnvelopeTest, StagesTakeTheTimeTheySay) {
  Patch patch;
  patch.attack_s = 0.1f;
  patch.decay_s = 0.2f;
  patch.sustain = 0.5f;
  patch.release_s = 0.3f;
  Envelope envelope;
  const auto run = [&](float seconds) {
    float level = 0;
    for (int i = 0; i < static_cast<int>(seconds * kRate); ++i) level = envelope.Next(patch, kRate);
    return level;
  };

  envelope.Gate(true);
  EXPECT_LT(run(0.09f), 1.0f);
  EXPECT_NEAR(run(0.0102f), 1.0f, 0.01f);
  EXPECT_NEAR(run(0.2f), 0.5f, 0.002f);
  EXPECT_NEAR(run(1.0f), 0.5f, 0.001f);
  envelope.Gate(false);
  run(0.2f);
  EXPECT_FALSE(envelope.idle());
  run(0.1f);
  EXPECT_TRUE(envelope.idle());
}

TEST(EnvelopeTest, RestartingMidReleaseDoesNotJump) {
  Patch patch;
  patch.attack_s = 0.01f;
  patch.sustain = 1.0f;
  patch.release_s = 0.1f;
  Envelope envelope;
  envelope.Gate(true);
  for (int i = 0; i < 4800; ++i) envelope.Next(patch, kRate);
  envelope.Gate(false);
  float last = 0;
  for (int i = 0; i < 480; ++i) last = envelope.Next(patch, kRate);
  ASSERT_GT(last, 0.1f);
  envelope.Gate(true);
  EXPECT_NEAR(envelope.Next(patch, kRate), last, 0.01f);
}

// The editor draws Magnitude, so it has to be what the filter does.
TEST(LowPassTest, MagnitudeIsWhatTheFilterDoes) {
  for (float resonance : {0.0f, 0.5f, 1.0f}) {
    for (float hz : {100.0f, 1000.0f, 2000.0f}) {
      LowPass filter;
      std::vector<float> out(24000);
      for (int i = 0; i < 48000; ++i) {
        const float in = static_cast<float>(std::sin(2 * std::numbers::pi * hz * i / kRate));
        const float sample = filter.Process(in, 1000.0f, resonance, kRate);
        if (i >= 24000) out[static_cast<size_t>(i - 24000)] = sample;
      }
      const float expected = LowPass::Magnitude(hz, 1000.0f, resonance);
      EXPECT_NEAR(Tone(out, hz) / expected, 1.0f, 0.03f) << hz << " Hz, " << resonance;
    }
  }
  EXPECT_NEAR(LowPass::Magnitude(20.0f, 1000.0f, 0.5f), 1.0f, 0.01f);
  EXPECT_LT(LowPass::Magnitude(8000.0f, 1000.0f, 0.5f), 0.02f);
  EXPECT_GT(LowPass::Magnitude(1000.0f, 1000.0f, 1.0f),
            4 * LowPass::Magnitude(1000.0f, 1000.0f, 0.0f));
}

TEST(OscillatorTest, ThePulseFallsOnTheSampleItsCorrectionDoes) {
  // The phase gets nearer to the width than a float can tell, without reaching
  // it: MIDI note 73 at 44.1 kHz.
  Oscillator oscillator;
  float out = 0.0f;
  for (int n = 1; n <= 6902; ++n) out = oscillator.Next(Wave::kPulse, 0.012570641935f, 0.75f);
  EXPECT_NEAR(out, -0.5f, 1e-3f);
}

}  // namespace
}  // namespace moono
