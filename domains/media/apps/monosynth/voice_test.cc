#include "domains/media/apps/monosynth/voice.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

namespace monosynth {
namespace {

constexpr float kRate = 48000.0f;

// Filter wide open and a square envelope: what comes out is the oscillator.
Patch Plain() {
  Patch patch;
  patch.cutoff_hz = 20000.0f;
  patch.resonance = 0.0f;
  patch.sweep_octaves = 0.0f;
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
  for (Wave wave : {Wave::kSaw, Wave::kSquare, Wave::kTriangle}) {
    Patch patch = Plain();
    patch.wave = wave;
    voice.Silence();
    voice.NoteOn(69, 1.0f);
    EXPECT_NEAR(Pitch(patch), 440.0f, 0.5f) << static_cast<int>(wave);
  }
}

TEST_F(VoiceTest, OscillatorDoesNotAlias) {
  Patch patch = Plain();
  for (Wave wave : {Wave::kSaw, Wave::kSquare}) {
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
  patch.sweep_octaves = 6.0f;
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
  EXPECT_LT(step([](Patch& p) { p.cutoff_hz = 6400.0f; }), steady + 0.03f);
  EXPECT_LT(step([](Patch& p) { p.sweep_octaves = 6.0f; }), steady + 0.03f);
}

TEST_F(VoiceTest, CutoffDarkensTheNoteAndSweepOpensItAgain) {
  const auto harmonic = [&](float cutoff, float sweep) {
    Patch patch = Plain();
    patch.cutoff_hz = cutoff;
    patch.sweep_octaves = sweep;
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

}  // namespace
}  // namespace monosynth
