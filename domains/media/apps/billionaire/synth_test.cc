#include "domains/media/apps/billionaire/synth.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <numbers>
#include <random>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "domains/media/libs/audio/testing/signal.h"

namespace billionaire {
namespace {

using audio::testing::LargestStep;
using audio::testing::Peak;

constexpr float kRate = 48000.0f;

float Hz(float note) { return 440.0f * std::exp2((note - 69.0f) / 12.0f); }

// Every operator silent, and steady while a key is down once turned up.
Patch Plain() {
  Patch patch;
  for (Operator& op : patch.operators)
    op = {.level = 0.0f, .contour = {.sustain = 1.0f, .release_s = 0.02f}};
  patch.level = 0.2f;
  patch.spread = 0.0f;
  patch.velocity = 1.0f;
  return patch;
}

int Named(const std::string& name) {
  for (size_t i = 0; i < kAlgorithms.size(); ++i)
    if (kAlgorithms[i].name == name) return static_cast<int>(i);
  ADD_FAILURE() << name;
  return 0;
}

class SynthTest : public ::testing::Test {
 protected:
  SynthTest() { synth.Prepare(kRate); }

  std::vector<float> Render(const Patch& patch, float seconds, float Frame::*side = &Frame::left) {
    std::vector<float> out(static_cast<size_t>(seconds * kRate));
    for (float& sample : out) sample = synth.Next(patch).*side;
    return out;
  }
  // How loud a frequency is in the next half second, on one side.
  float At(const Patch& patch, float hz, float Frame::*side = &Frame::left) {
    Synth copy = synth;  // Listening doesn't move it on.
    std::vector<float> out(static_cast<size_t>(kRate / 2));
    for (float& sample : out) sample = copy.Next(patch).*side;
    return audio::testing::Tone(out, hz, kRate);
  }
  int Sounding() const { return std::popcount(synth.sounding()); }

  static constexpr float kAudible = 0.02f;
  static constexpr float kGone = 0.001f;
  Synth synth;
  const Patch plain = Plain();
};

TEST_F(SynthTest, OneOperatorIsASineAtItsRatio) {
  Patch patch = plain;
  patch.operators[0].level = 1.0f;
  for (const auto& [coarse, fine, ratio] :
       {std::tuple{1.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.5f}, {3.0f, 0.5f, 3.5f}}) {
    patch.operators[0].coarse = coarse;
    patch.operators[0].fine = fine;
    synth.Silence();
    synth.NoteOn(57, 1.0f);
    const auto out = Render(patch, 1.0f);
    const std::vector<float> steady(out.begin() + 4800, out.end());
    const float peak = Peak(steady);
    EXPECT_GT(peak, kAudible);
    EXPECT_NEAR(audio::testing::Tone(steady, 220.0f * ratio, kRate), peak, 0.02f * peak) << ratio;
  }
}

// What each wave should be, `cycles` in, with no limit to its partials.
double Ideal(Wave wave, double cycles) {
  const double at = cycles - std::floor(cycles);
  const double sine = std::sin(2.0 * std::numbers::pi * at);
  switch (wave) {
    case Wave::kSine:
      return sine;
    case Wave::kHalf:
      return 1.5 * (std::max(sine, 0.0) - std::numbers::inv_pi);
    case Wave::kTriangle:
      return std::asin(sine) * 2.0 * std::numbers::inv_pi;
    case Wave::kSaw:
      return 2.0 * (at < 0.5 ? at : at - 1.0);
    case Wave::kSquare:
      return at < 0.5 ? 0.75 : -0.75;
  }
}

// 1 for the same but for their level.
double Alike(const std::vector<float>& a, const std::vector<float>& b) {
  double both = 0.0, one = 0.0, other = 0.0;
  for (size_t i = 0; i < a.size(); ++i) {
    both += static_cast<double>(a[i] * b[i]);
    one += static_cast<double>(a[i] * a[i]);
    other += static_cast<double>(b[i] * b[i]);
  }
  return both / std::sqrt(one * other);
}

class WaveTest : public SynthTest, public ::testing::WithParamInterface<size_t> {
 protected:
  const Wave wave = static_cast<Wave>(GetParam());
};
INSTANTIATE_TEST_SUITE_P(Waves, WaveTest, ::testing::Range<size_t>(0, kWaves.size()),
                         [](const auto& info) { return std::string(kWaves[info.param]); });

TEST_P(WaveTest, ItPlaysAndDrawsWhatItIsNamed) {
  Patch patch = plain;
  patch.operators[0].level = 1.0f;
  patch.operators[0].wave = wave;
  patch.operators[0].contour.attack_s = 0.0f;
  synth.NoteOn(33, 1.0f);  // 55 Hz.
  const auto played = Render(patch, 1.0f);
  std::vector<float> ideal, drawn;
  float loud = 0.0f, middle = 0.0f;
  for (size_t i = 0; i < played.size(); ++i) {
    const double cycles = 55.0 * static_cast<double>(i + 1) / static_cast<double>(kRate);
    ideal.push_back(static_cast<float>(Ideal(wave, cycles)));
    drawn.push_back(Shape(patch, static_cast<float>(cycles)));
    loud += played[i] * played[i];
    middle += played[i];
  }
  EXPECT_GT(Alike(played, ideal), 0.995);
  EXPECT_GT(Alike(drawn, ideal), 0.995);
  // About as loud as any other, and centred.
  synth.Silence();
  patch.operators[0].wave = Wave::kSine;
  synth.NoteOn(33, 1.0f);
  float sine = 0.0f;
  for (float sample : Render(patch, 1.0f)) sine += sample * sample;
  EXPECT_NEAR(std::sqrt(loud / sine), 1.0f, 0.25f);
  EXPECT_LT(std::abs(middle) / static_cast<float>(played.size()), 0.01f * Peak(played));
}

TEST_F(SynthTest, ALowSawKeepsItsHighPartials) {
  Patch patch = plain;
  patch.operators[0].level = 1.0f;
  patch.operators[0].wave = Wave::kSaw;
  synth.NoteOn(33, 1.0f);
  Render(patch, 0.1f);
  EXPECT_NEAR(100.0f * At(patch, 5500.0f) / At(patch, 55.0f), 1.0f, 0.1f);
}

// The Bessel function of the first kind, from its integral.
float Bessel(int order, float x) {
  constexpr int kSteps = 256;
  double sum = 0.0;
  for (int i = 0; i < kSteps; ++i) {
    const double angle = 2.0 * std::numbers::pi * i / kSteps;
    sum += std::cos(order * angle - static_cast<double>(x) * std::sin(angle));
  }
  return static_cast<float>(sum / kSteps);
}

TEST_F(SynthTest, TheLowestSawsReachAsHighAsTheirTablesDo) {
  Patch patch = plain;
  patch.operators[0].level = 1.0f;
  patch.operators[0].wave = Wave::kSaw;
  synth.NoteOn(21, 1.0f);
  Render(patch, 0.1f);
  EXPECT_NEAR(At(patch, 200.0f * Hz(21)) / At(patch, 100.0f * Hz(21)), 0.5f, 0.05f);
}

// The sidebands of a sine modulated by another are Bessel functions of the depth.
TEST_F(SynthTest, ModulationMakesTheSidebandsItShould) {
  Patch patch = plain;
  patch.operators[0].level = 1.0f;
  patch.operators[0].coarse = 8.0f;
  synth.NoteOn(57, 1.0f);
  Render(patch, 0.1f);
  const float whole = At(patch, 8 * 220.0f);
  for (float level : {0.2f, 0.4f, 0.6f}) {
    patch.operators[1].level = level;
    Render(patch, 0.2f);
    const float depth = kDeepest * level * level;
    for (int side = -4; side <= 4; ++side) {
      EXPECT_NEAR(At(patch, static_cast<float>(8 + side) * 220.0f) / whole,
                  std::abs(Bessel(side, depth)), 0.02f)
          << level << " " << side;
    }
  }
}

// Works the wave out from the name, which has chains such as "3+4>2>1" between commas.
float FromTheName(const Patch& patch, double cycles) {
  std::array<std::vector<size_t>, kOperators> onto;  // What modulates each.
  std::vector<size_t> from, group, heard;
  for (char c : std::string(patch.wiring().name) + ",") {
    if (c >= '1' && c <= '4') group.push_back(static_cast<size_t>(c - '1'));
    if (c != '>' && c != ',') continue;
    for (size_t target : group) onto[target].insert(onto[target].end(), from.begin(), from.end());
    if (c == ',') heard.insert(heard.end(), group.begin(), group.end());
    from = c == ',' ? std::vector<size_t>{} : group;
    group.clear();
  }
  std::array<double, kOperators> out{};
  for (size_t i = kOperators; i-- > 0;) {
    const Operator& op = patch.operators[i];
    double push = 0.0;
    for (size_t j : onto[i]) push += static_cast<double>(kDeepest) * out[j];
    out[i] =
        static_cast<double>(op.level * op.level) *
        Ideal(op.wave, cycles * static_cast<double>(op.ratio()) + push / 2.0 / std::numbers::pi);
  }
  double sum = 0.0;
  for (size_t i : heard) sum += out[i];
  return static_cast<float>(sum);
}

TEST_F(SynthTest, EveryAlgorithmPlaysAndDrawsWhatItIsNamed) {
  for (size_t a = 0; a < kAlgorithms.size(); ++a) {
    Patch patch = plain;
    patch.algorithm = static_cast<int>(a);
    for (size_t i = 0; i < kOperators; ++i) {
      patch.operators[i].coarse = static_cast<float>(i + 1);
      patch.operators[i].level = 0.45f - 0.03f * static_cast<float>(i);
      patch.operators[i].contour.attack_s = 0.0f;
    }
    synth.Silence();
    synth.NoteOn(33, 1.0f);  // 55 Hz.
    const auto played = Render(patch, 0.5f);
    std::vector<float> named, drawn;
    for (size_t i = 0; i < played.size(); ++i) {
      const double cycles = 55.0 * static_cast<double>(i + 1) / static_cast<double>(kRate);
      named.push_back(FromTheName(patch, cycles));
      drawn.push_back(Shape(patch, static_cast<float>(cycles)));
    }
    EXPECT_GT(Alike(played, named), 0.999) << kAlgorithms[a].name;
    EXPECT_GT(Alike(drawn, named), 0.999) << kAlgorithms[a].name;
  }
}

TEST_P(WaveTest, ItModulatesAsItIsNamed) {
  Patch patch = plain;
  patch.operators[0].level = 1.0f;
  patch.operators[0].contour.attack_s = patch.operators[1].contour.attack_s = 0.0f;
  patch.operators[1].level = 0.5f;
  patch.operators[1].wave = wave;
  synth.NoteOn(33, 1.0f);
  const auto played = Render(patch, 0.5f);
  std::vector<float> named, drawn;
  for (size_t i = 0; i < played.size(); ++i) {
    const double cycles = 55.0 * static_cast<double>(i + 1) / static_cast<double>(kRate);
    named.push_back(FromTheName(patch, cycles));
    drawn.push_back(Shape(patch, static_cast<float>(cycles)));
  }
  EXPECT_GT(Alike(played, named), 0.98);
  EXPECT_GT(Alike(drawn, named), 0.98);
}

TEST_F(SynthTest, AnAlgorithmIsAboutAsLoudHoweverManyItHears) {
  std::vector<float> powers;
  for (const char* name : {"4>3>2>1", "2>1, 4>3", "4>1+2+3", "4, 3, 2, 1"}) {
    Patch patch = plain;
    patch.algorithm = Named(name);
    for (size_t i = 0; i < kOperators; ++i) {
      patch.operators[i].coarse = static_cast<float>(i + 1);
      patch.operators[i].level = patch.wiring().heard[i] ? 1.0f : 0.0f;
    }
    synth.Silence();
    synth.NoteOn(57, 1.0f);
    Render(patch, 0.1f);
    float power = 0.0f;
    for (float sample : Render(patch, 0.5f)) power += sample * sample;
    powers.push_back(power);
  }
  const auto [least, most] = std::ranges::minmax(powers);
  EXPECT_LT(most, 1.1f * least);
}

TEST_F(SynthTest, TheFourthOperatorsLevelLeavesItsFeedbackAlone) {
  Patch patch = plain;
  patch.algorithm = Named("4, 3, 2, 1");
  patch.feedback = 0.8f;
  const auto second = [&](float level) {
    patch.operators[3].level = level;
    synth.Silence();
    synth.NoteOn(45, 1.0f);
    Render(patch, 0.1f);
    return At(patch, 220.0f) / At(patch, 110.0f);
  };
  EXPECT_NEAR(second(0.4f), second(1.0f), 0.02f);
}

TEST_F(SynthTest, FeedbackTurnsTheFourthOperatorTowardsASaw) {
  Patch patch = plain;
  patch.algorithm = Named("4, 3, 2, 1");
  patch.operators[3].level = 1.0f;
  synth.NoteOn(45, 1.0f);
  Render(patch, 0.1f);
  EXPECT_LT(At(patch, 220.0f), 0.01f * At(patch, 110.0f));
  patch.feedback = 0.8f;
  Render(patch, 0.2f);
  float before = At(patch, 110.0f);
  EXPECT_GT(At(patch, 220.0f), 0.3f * before);
  for (int harmonic = 2; harmonic < 8; ++harmonic) {
    const float now = At(patch, 110.0f * static_cast<float>(harmonic));
    EXPECT_LT(now, before) << harmonic;
    EXPECT_GT(now, 0.01f * before) << harmonic;
    before = now;
  }
}

// Wherever it is played, nothing lands between the harmonics but far below them.
// What is in no harmonic's place against what is, in dB, of a period with `cycles` in it.
double Folded(const std::vector<float>& wave, int period, int cycles) {
  double kept = 0.0, folded = 0.0;
  for (int bin = 1; bin < period / 3; ++bin) {  // Up to 16 kHz.
    double re = 0.0, im = 0.0;
    for (int i = 0; i < period; ++i) {
      const double angle = 2.0 * std::numbers::pi * (bin * i % period) / period;
      re += static_cast<double>(wave[static_cast<size_t>(i)]) * std::cos(angle);
      im += static_cast<double>(wave[static_cast<size_t>(i)]) * std::sin(angle);
    }
    (bin % cycles == 0 ? kept : folded) += re * re + im * im;
  }
  return 10.0 * std::log10(folded / kept);
}

TEST_P(WaveTest, DeepModulationHighUpDoesNotAlias) {
  constexpr int kPeriod = 997;  // A prime, so that a partial folded back is in no harmonic's place.
  for (size_t a = 0; a < kAlgorithms.size(); ++a) {
    for (int cycles : {5, 11, 23, 44, 87}) {  // About 240 Hz to 4.2 kHz.
      for (float coarse : {1.0f, 3.0f, 14.0f}) {
        Patch patch = plain;
        patch.algorithm = static_cast<int>(a);
        patch.feedback = 1.0f;
        for (size_t i = 0; i < kOperators; ++i) {
          patch.operators[i].level = 1.0f;
          patch.operators[i].wave = wave;
          patch.operators[i].coarse = patch.wiring().heard[i] ? 1.0f : coarse;
        }
        const float hz = kRate * static_cast<float>(cycles) / kPeriod;
        synth.Silence();
        synth.Bend(12.0f * std::log2(hz / 440.0f));
        synth.NoteOn(69, 1.0f);
        Render(patch, 0.25f);
        EXPECT_LT(Folded(Render(patch, 1.01f * kPeriod / kRate), kPeriod, cycles), -50.0)
            << kAlgorithms[a].name << " " << hz << " Hz x" << coarse;
      }
    }
  }
}

// Each in a chain spreads out what the one before has spread already.
TEST_F(SynthTest, AChainOfModulatorsDoesNotAlias) {
  constexpr int kPeriod = 997;
  for (int cycles : {5, 11, 23, 44}) {
    for (float middle : {3.0f, 7.0f, 11.0f}) {
      Patch patch = plain;
      patch.algorithm = Named("4>3>2>1");
      const float ratios[] = {1.0f, 1.0f, middle, 1.0f};
      for (size_t i = 0; i < kOperators; ++i) {
        patch.operators[i].coarse = ratios[i];
        patch.operators[i].level = 0.9f;
      }
      const float hz = kRate * static_cast<float>(cycles) / kPeriod;
      synth.Silence();
      synth.Bend(12.0f * std::log2(hz / 440.0f));
      synth.NoteOn(69, 1.0f);
      Render(patch, 0.25f);
      EXPECT_LT(Folded(Render(patch, 1.01f * kPeriod / kRate), kPeriod, cycles), -45.0)
          << hz << " Hz x" << middle;
    }
  }
}

TEST_F(SynthTest, TheDrawingHasTheFeedbackThatPlays) {
  Patch patch = plain;
  patch.algorithm = Named("4, 3, 2, 1");
  patch.operators[3].level = 1.0f;
  patch.feedback = 0.8f;
  std::vector<float> drawn(4800);
  for (size_t i = 0; i < drawn.size(); ++i) drawn[i] = Shape(patch, static_cast<float>(i) / 240.0f);
  synth.NoteOn(45, 1.0f);
  Render(patch, 0.1f);
  const float played = At(patch, 220.0f) / At(patch, 110.0f);
  EXPECT_NEAR(
      audio::testing::Tone(drawn, 400.0f, kRate) / audio::testing::Tone(drawn, 200.0f, kRate),
      played, 0.05f);
}

TEST_F(SynthTest, AnOperatorTooHighToPlayIsSilent) {
  Patch patch = plain;
  patch.operators[0] = {.coarse = 16.0f, .level = 1.0f, .contour = plain.operators[0].contour};
  synth.NoteOn(100, 1.0f);
  EXPECT_EQ(Peak(Render(patch, 0.1f)), 0.0f);
  EXPECT_EQ(Sounding(), 1);
}

TEST_F(SynthTest, EachOperatorHasAnEnvelopeOfItsOwn) {
  Patch patch = plain;
  patch.operators[0].level = 1.0f;
  patch.operators[0].coarse = 4.0f;
  patch.operators[1].level = 0.5f;
  patch.operators[1].contour = {.decay_s = 0.3f, .sustain = 0.0f, .release_s = 0.02f};
  synth.NoteOn(57, 1.0f);
  const float bright = At(patch, 5 * 220.0f);
  Render(patch, 0.5f);
  EXPECT_LT(At(patch, 5 * 220.0f), 0.05f * bright);  // A sine again.
  EXPECT_GT(At(patch, 4 * 220.0f), kAudible);
}

// Whatever only modulates is not heard by itself, however long it rings.
TEST_F(SynthTest, AVoiceIsFreeOnceWhatIsHeardHasReleased) {
  Patch patch = plain;
  patch.operators[0].level = patch.operators[1].level = 1.0f;
  patch.operators[1].contour.release_s = 5.0f;
  synth.NoteOn(60, 1.0f);
  Render(patch, 0.05f);
  synth.NoteOff(60);
  Render(patch, 0.005f);
  EXPECT_EQ(Sounding(), 1);
  Render(patch, 0.05f);
  EXPECT_EQ(Sounding(), 0);

  patch.algorithm = Named("4, 3, 2, 1");
  synth.NoteOn(60, 1.0f);
  Render(patch, 0.05f);
  synth.NoteOff(60);
  Render(patch, 0.05f);
  EXPECT_EQ(Sounding(), 1);
}

TEST_F(SynthTest, ASofterNoteIsQuieterAndDuller) {
  Patch patch = plain;
  patch.operators[0].level = 1.0f;
  patch.operators[0].coarse = 4.0f;
  patch.operators[1].level = 0.4f;
  const auto played = [&](float velocity) {
    synth.Silence();
    synth.NoteOn(57, velocity);
    Render(patch, 0.1f);
    return std::pair(At(patch, 4 * 220.0f), At(patch, 5 * 220.0f));
  };
  const auto hard = played(1.0f), soft = played(0.3f);
  EXPECT_LT(soft.first, 0.7f * hard.first);
  EXPECT_LT(soft.second / soft.first, 0.5f * hard.second / hard.first);
  patch.velocity = 0.0f;
  EXPECT_EQ(played(0.3f), played(1.0f));
}

TEST_F(SynthTest, AChordSoundsEveryNoteAndReleasingOneLeavesTheRest) {
  Patch patch = plain;
  patch.operators[0].level = 1.0f;
  for (int note : {60, 64, 67}) synth.NoteOn(note, 1.0f);
  Render(patch, 0.1f);
  for (float note : {60.0f, 64.0f, 67.0f}) EXPECT_GT(At(patch, Hz(note)), kAudible) << note;
  synth.NoteOff(64);
  Render(patch, 0.1f);
  EXPECT_LT(At(patch, Hz(64)), kGone);
  EXPECT_GT(At(patch, Hz(60)), kAudible);
  EXPECT_EQ(Sounding(), 2);
}

// A free voice keeps nothing from the note it last played.
TEST_F(SynthTest, EveryNoteStartsTheSame) {
  Patch patch;
  patch.feedback = 1.0f;
  patch.spread = 1.0f;
  for (Operator& op : patch.operators) op.level = 0.7f;
  patch.operators[2].contour.attack_s = 0.5f;
  patch.operators[2].contour.release_s = 5.0f;
  synth.NoteOn(60, 1.0f);
  const auto first = Render(patch, 0.3f);
  synth.NoteOff(60);
  Render(patch, 0.4f);
  synth.NoteOn(50, 0.1f);
  Patch other = patch;
  other.operators[1].coarse = 5.0f;
  other.algorithm = 5;
  Render(other, 0.6f);
  synth.NoteOff(50);
  Render(patch, 0.4f);
  ASSERT_EQ(Sounding(), 0);
  synth.NoteOn(60, 1.0f);
  // Nothing to glide over, so it starts at once.
  EXPECT_EQ(Render(patch, 0.3f), first);
}

// A key struck again while it still slides doesn't leap to where it was going.
TEST_F(SynthTest, StrikingANoteAgainCarriesOnItsGlide) {
  Patch patch = plain;
  patch.operators[0].level = 1.0f;
  patch.glide_s = 1.0f;
  synth.NoteOn(36, 1.0f);
  Render(patch, 0.1f);
  synth.NoteOff(36);
  Render(patch, 0.1f);
  const auto rises = [&] {  // In a tenth of a second.
    const auto out = Render(patch, 0.1f);
    int count = 0;
    for (size_t i = 1; i < out.size(); ++i) count += out[i - 1] < 0.0f && out[i] >= 0.0f;
    return count;
  };
  synth.NoteOn(72, 1.0f);
  const int before = rises();
  synth.NoteOn(72, 1.0f);
  const int after = rises();
  EXPECT_GE(after, before);
  EXPECT_LT(after, 3 * before);
}

class OneVoiceTest : public SynthTest {
 protected:
  OneVoiceTest() {
    patch.operators[0].level = 1.0f;
    // Falls to a tenth, which tells whether it was struck again.
    patch.operators[0].contour = {.decay_s = 0.1f, .sustain = 0.1f, .release_s = 0.02f};
    Use(VoiceMode::kMono);
  }
  void Use(VoiceMode mode) {
    patch.voice_mode = mode;
    synth.Follow({}, patch);
  }
  // A note until it has settled.
  void Settle(int note) {
    synth.NoteOn(note, 1.0f);
    Render(patch, 0.8f);
  }
  bool Struck() {
    Render(patch, 0.01f);
    return synth.newest().levels()[0] > 0.5f;
  }
  // How often it goes round each second, for the next tenth of one.
  float Pitch() {
    const auto out = Render(patch, 0.1f);
    std::vector<float> ups;
    for (size_t i = 1; i < out.size(); ++i)
      if (out[i - 1] < 0.0f && out[i] >= 0.0f)
        ups.push_back(static_cast<float>(i) - out[i] / (out[i] - out[i - 1]));
    return kRate * static_cast<float>(ups.size() - 1) / (ups.back() - ups.front());
  }

  Patch patch = plain;
};

TEST_F(OneVoiceTest, ANewKeyTakesOverAndLettingGoGoesBack) {
  for (const VoiceMode mode : {VoiceMode::kMono, VoiceMode::kLegato}) {
    Use(mode);
    for (int note : {60, 64, 67}) synth.NoteOn(note, 1.0f);
    Render(patch, 0.05f);
    EXPECT_EQ(Sounding(), 1);
    EXPECT_NEAR(Pitch(), Hz(67), 1.0f);
    synth.NoteOff(64);  // Heard by nobody.
    EXPECT_NEAR(Pitch(), Hz(67), 1.0f);
    Render(patch, 0.5f);
    synth.NoteOff(67);
    EXPECT_FALSE(Struck());
    EXPECT_NEAR(Pitch(), Hz(60), 1.0f);
    synth.NoteOff(60);
    Render(patch, 0.3f);
    EXPECT_EQ(Sounding(), 0);
  }
}

TEST_F(OneVoiceTest, OnlyLegatoCarriesOnAndOnlyWhileAKeyIsDown) {
  Settle(48);
  synth.NoteOn(60, 1.0f);
  EXPECT_TRUE(Struck());
  synth.ReleaseAll();
  Render(patch, 0.3f);

  Use(VoiceMode::kLegato);
  Settle(48);
  synth.NoteOn(60, 1.0f);
  EXPECT_FALSE(Struck());
  synth.NoteOn(60, 1.0f);  // Again, without its end in between.
  synth.NoteOff(48);
  EXPECT_FALSE(Struck());
  synth.NoteOn(60, 1.0f);  // And now with no other down.
  EXPECT_TRUE(Struck());
  synth.NoteOff(60);
  synth.NoteOn(62, 1.0f);
  EXPECT_TRUE(Struck());
}

// A bass slides by overlapping its notes, and the rest of the line doesn't.
TEST_F(OneVoiceTest, LegatoGlidesOnlyBetweenTiedNotes) {
  patch.glide_s = 0.4f;
  const auto starts = [&](VoiceMode mode, bool tied) {
    synth.Silence();
    Use(mode);
    Settle(48);
    if (!tied) synth.NoteOff(48);
    synth.NoteOn(60, 1.0f);
    return Pitch();
  };
  EXPECT_LT(starts(VoiceMode::kLegato, true), 0.9f * Hz(60));
  EXPECT_NEAR(starts(VoiceMode::kLegato, false), Hz(60), 2.0f);
  EXPECT_LT(starts(VoiceMode::kMono, true), 0.9f * Hz(60));
  EXPECT_LT(starts(VoiceMode::kMono, false), 0.9f * Hz(60));
}

// Even to the note it was still on its way to.
TEST_F(OneVoiceTest, AnUntiedLegatoNoteDropsTheGlideThatWasUnderWay) {
  patch.glide_s = 1.0f;
  patch.operators[0].contour.release_s = 1.0f;
  Use(VoiceMode::kLegato);
  Settle(48);
  synth.NoteOn(72, 1.0f);
  Render(patch, 0.05f);
  synth.NoteOff(48);
  synth.NoteOff(72);
  Render(patch, 0.05f);
  synth.NoteOn(72, 1.0f);
  EXPECT_NEAR(Pitch(), Hz(72), 2.0f);
}

TEST_F(OneVoiceTest, OneKeptFromAChordMovesToTheMiddle) {
  patch.operators[0].contour.sustain = 1.0f;
  patch.spread = 1.0f;
  Use(VoiceMode::kPoly);
  for (int note : {60, 64}) synth.NoteOn(note, 1.0f);
  Render(patch, 0.2f);
  Use(VoiceMode::kLegato);
  Render(patch, 0.3f);
  EXPECT_NEAR(At(patch, Hz(64)) / At(patch, Hz(64), &Frame::right), 1.0f, 0.01f);
}

TEST_F(OneVoiceTest, AGlideCutShortCarriesOnFromWhereItWas) {
  patch.glide_s = 2.0f;
  for (const VoiceMode mode : {VoiceMode::kMono, VoiceMode::kLegato}) {
    synth.Silence();
    Use(mode);
    Settle(48);
    synth.NoteOn(72, 1.0f);
    const float before = Pitch();
    synth.NoteOn(74, 1.0f);
    const float after = Pitch();
    EXPECT_GT(after, before);
    EXPECT_LT(after, 1.6f * before);
    synth.NoteOff(74);
    synth.NoteOff(72);
    const float turned = Pitch();
    EXPECT_GT(turned, 0.8f * after);
    EXPECT_LT(Pitch(), turned);  // On its way back.
  }
}

TEST_F(OneVoiceTest, OnlyWhatStrikesStartsAnLfoAgain) {
  patch.lfo_1.level_1 = 1.0f;
  patch.operators[0].level = 0.0f;
  patch.operators[0].contour.sustain = 1.0f;
  patch.swings[0] = {.hz = 2.0f, .shape = LfoShape::kSawDown, .run = LfoRun::kOnce};
  Settle(48);
  EXPECT_LT(Peak(Render(patch, 0.05f)), 0.01f);  // It has run out.
  synth.NoteOn(60, 1.0f);
  EXPECT_GT(Peak(Render(patch, 0.05f)), 0.03f);
  synth.ReleaseAll();
  Render(patch, 0.8f);
  Use(VoiceMode::kLegato);
  Settle(48);
  synth.NoteOn(60, 1.0f);
  EXPECT_LT(Peak(Render(patch, 0.05f)), 0.01f);
}

TEST_F(OneVoiceTest, ChangingItUnderAChordKeepsTheNewestNote) {
  Use(VoiceMode::kPoly);
  for (int note : {60, 64, 67, 71}) synth.NoteOn(note, 1.0f);
  synth.NoteOff(71);
  Render(patch, 0.2f);
  EXPECT_EQ(Sounding(), 3);
  Use(VoiceMode::kMono);
  Render(patch, 0.2f);
  EXPECT_EQ(Sounding(), 1);
  EXPECT_NEAR(Pitch(), Hz(67), 1.0f);
  Use(VoiceMode::kPoly);
  synth.NoteOn(72, 1.0f);
  Render(patch, 0.01f);
  EXPECT_EQ(Sounding(), 2);
  for (int note : {60, 64, 67, 72}) synth.NoteOff(note);
  Render(patch, 0.3f);
  EXPECT_EQ(Sounding(), 0);
}

// It has no voice to carry on.
TEST_F(OneVoiceTest, AKeyWhoseVoiceWasTakenDoesNotTieTheNext) {
  Use(VoiceMode::kPoly);
  for (int note = 48; note <= 48 + Synth::kVoices; ++note) synth.NoteOn(note, 1.0f);
  for (int note = 49; note <= 48 + Synth::kVoices; ++note) synth.NoteOff(note);
  Render(patch, 0.3f);
  EXPECT_EQ(Sounding(), 0);
  Use(VoiceMode::kLegato);
  synth.NoteOn(60, 1.0f);
  EXPECT_TRUE(Struck());
}

// Detuned operators drift apart while a note is held, and would start the next one anywhere.
TEST_F(OneVoiceTest, ALineAttacksTheSameOnEveryPass) {
  patch.algorithm = Named("4, 3, 2, 1");
  for (size_t i = 0; i < kOperators; ++i) {
    patch.operators[i] = patch.operators[0];
    patch.operators[i].wave = Wave::kSaw;
    patch.operators[i].fine = 0.013f * static_cast<float>(i);
  }
  patch.glide_s = 0.03f;
  for (const bool overlaps : {false, true}) {
    synth.Silence();
    const auto bar = [&] {
      std::vector<float> out;
      for (int note : {29, 36, 36, 32}) {
        synth.NoteOn(note, 1.0f);
        for (float sample : Render(patch, 0.08f)) out.push_back(sample);
        if (overlaps) continue;
        synth.NoteOff(note);
        for (float sample : Render(patch, 0.004f)) out.push_back(sample);
      }
      return out;
    };
    bar();
    const auto second = bar(), third = bar();
    float differs = 0.0f;
    for (size_t i = 0; i < second.size(); ++i)
      differs = std::max(differs, std::abs(second[i] - third[i]));
    EXPECT_LT(differs, 1e-3f * Peak(second)) << overlaps;
  }
}

TEST_F(OneVoiceTest, AStrikeCutsEvenALongRelease) {
  patch.operators[0].contour.release_s = 5.0f;
  Settle(48);
  synth.NoteOff(48);
  synth.NoteOn(60, 1.0f);
  Render(patch, 0.02f);
  EXPECT_EQ(Sounding(), 1);
}

TEST_F(OneVoiceTest, AVoiceThatWasCutStartsWhole) {
  const auto strike = [&] {
    synth.NoteOn(60, 1.0f);
    const auto out = Render(patch, 0.02f);
    synth.ReleaseAll();
    Render(patch, 0.3f);
    return out;
  };
  const auto first = strike();
  for (int note : {48, 50}) synth.NoteOn(note, 1.0f), Render(patch, 0.02f);
  synth.ReleaseAll();
  Render(patch, 0.3f);
  EXPECT_EQ(strike(), first);
}

TEST_F(OneVoiceTest, AChordHoldsFromBlockToBlock) {
  Use(VoiceMode::kPoly);
  for (int note : {60, 64, 67}) synth.NoteOn(note, 1.0f);
  Use(VoiceMode::kPoly);
  Render(patch, 0.3f);
  EXPECT_EQ(Sounding(), 3);
}

// Or the next note would go back to one of them.
TEST_F(OneVoiceTest, StoppingForgetsTheKeysThatWereDown) {
  for (const auto stop : {&Synth::ReleaseAll, &Synth::Silence}) {
    synth.NoteOn(48, 1.0f);
    (synth.*stop)();
    synth.NoteOn(60, 1.0f);
    synth.NoteOff(60);
    Render(patch, 0.3f);
    EXPECT_EQ(Sounding(), 0);
  }
}

TEST_F(OneVoiceTest, ALegatoSlideKeepsItsVelocity) {
  patch.operators[0].contour.sustain = 1.0f;
  Use(VoiceMode::kLegato);
  Settle(60);
  const float before = Peak(Render(patch, 0.1f));
  synth.NoteOn(62, 0.1f);
  Render(patch, 0.2f);
  EXPECT_NEAR(Peak(Render(patch, 0.1f)), before, 0.02f * before);
}

TEST_F(OneVoiceTest, ATailKeepsItsPitchWhenAKeyWithNoVoiceIsLetGo) {
  Use(VoiceMode::kPoly);
  constexpr int kLast = 49 + Synth::kVoices;  // Two too many.
  for (int note = 48; note <= kLast; ++note) synth.NoteOn(note, 1.0f);
  for (int note = 50; note <= kLast; ++note) synth.NoteOff(note);
  Use(VoiceMode::kMono);
  synth.NoteOff(49);
  EXPECT_EQ(synth.newest().note(), kLast);
}

// Every voice still rings, one of them with the same note and a glide under way.
TEST_F(OneVoiceTest, AStrikeIsTheSameWithEveryVoiceBusy) {
  patch.glide_s = 1.0f;
  patch.operators[0].contour = {.attack_s = 0.05f, .sustain = 1.0f, .release_s = 1.0f};
  for (int most : {65, 66}) {  // With a voice to spare, and with none.
    synth.Silence();
    Use(VoiceMode::kPoly);
    synth.NoteOn(48, 1.0f);
    for (int note = 60; note <= most; ++note) synth.NoteOn(note, 1.0f);
    Render(patch, 0.05f);
    for (int note = 60; note <= most; ++note) synth.NoteOff(note);
    synth.NoteOff(48);
    Use(VoiceMode::kLegato);
    synth.NoteOn(60, 1.0f);
    synth.Next(patch);
    EXPECT_NEAR(synth.newest().pitch(), 60.0f, 0.01f) << most;
    EXPECT_LT(synth.newest().levels()[0], 0.1f) << most;
  }
}

TEST_F(OneVoiceTest, AStrikeWithEveryVoiceBusyDoesNotClick) {
  patch.operators[0].contour = {.attack_s = 0.01f, .sustain = 1.0f, .release_s = 1.0f};
  for (int after = 0; after < 20; ++after) {  // Wherever it is in its cycle.
    synth.Silence();
    Use(VoiceMode::kPoly);
    synth.NoteOn(60, 1.0f);  // The one to be taken, so loud that the rest hardly count.
    for (int i = 1; i < Synth::kVoices; ++i) synth.NoteOn(60 + i, 0.01f);
    auto out = Render(patch, 0.2f + 0.0002f * static_cast<float>(after));
    const float before = LargestStep(out);
    out = {out.back()};
    Use(VoiceMode::kMono);
    // The last of these comes round to the same voice again.
    const int strikes = std::array{1, 2, 3, 2 * Synth::kVoices + 1}[after % 4];
    for (int i = 0; i < strikes; ++i) synth.NoteOn(61 + i % 2, 1.0f);
    for (float sample : Render(patch, 0.05f)) out.push_back(sample);
    EXPECT_LT(LargestStep(out), 2.0f * before) << after;  // The new one adds its own.
  }
}

// Or knobs moved in what should be silence would be heard to slide.
TEST_F(OneVoiceTest, AfterSilenceANoteEndsWithItsRelease) {
  patch.operators[0].contour.release_s = 0.001f;
  for (int note = 48; note <= 48 + Synth::kVoices; ++note) synth.NoteOn(note, 1.0f);
  synth.Next(patch);  // With a voice dropped, and its fade under way.
  synth.Silence();
  synth.NoteOn(60, 1.0f);
  Render(patch, 0.001f);
  synth.NoteOff(60);
  Render(patch, 0.003f);
  EXPECT_EQ(Sounding(), 0);
  patch.level = 0.0f;
  synth.NoteOn(64, 1.0f);
  EXPECT_EQ(Peak(Render(patch, 0.01f)), 0.0f);
}

TEST_F(OneVoiceTest, SilenceLeavesNothingToFade) {
  Settle(60);
  for (int note : {61, 62, 63, 64, 65, 66, 67, 68, 69}) synth.NoteOn(note, 1.0f);
  synth.Next(patch);
  synth.Silence();
  synth.NoteOn(60, 1.0f);
  EXPECT_LT(std::abs(synth.Next(patch).left), 1e-3f);

  for (int after = 0; after < 10; ++after) {  // Wherever it is in its cycle.
    synth.NoteOn(60, 1.0f);
    Render(patch, 0.1f + 0.0004f * static_cast<float>(after));
    synth.Silence();
    for (int note = 48; note <= 48 + Synth::kVoices; ++note) synth.NoteOn(note, 1.0f);
    EXPECT_LT(std::abs(synth.Next(patch).left), 1e-3f) << after;
    synth.Silence();
  }
}

TEST_F(OneVoiceTest, AfterSilenceItPlaysAsIfNew) {
  std::mt19937 random(1);
  const auto pick = [&](int count) { return static_cast<int>(random() % unsigned(count)); };
  patch.glide_s = 0.02f;
  patch.operators[0].contour.release_s = 0.001f;
  for (int round = 0; round < 1000; ++round) {
    SCOPED_TRACE(round);
    Synth fresh;
    fresh.Prepare(kRate);
    synth.Silence();
    float differs = 0.0f;
    // Plays at random on both, but the second time only on the old one.
    const auto play = [&](bool both, int events) {
      for (int i = 0; i < events; ++i) {
        const int note = 48 + pick(12), does = pick(8),
                  samples = pick(std::array{
                      1, 20, 200}[static_cast<size_t>(pick(3))]);  // Mostly within a fade.
        if (does == 0) patch.voice_mode = static_cast<VoiceMode>(pick(3));
        if (does == 1) patch.level = 0.5f * static_cast<float>(pick(3));
        for (Synth* each : {&synth, &fresh}) {
          if (each == &fresh && !both) continue;
          each->Follow({}, patch);
          if (does > 4) each->NoteOff(note);
          if (does > 1 && does <= 4)
            for (int more = 0; more < (does == 4 ? 10 : 1); ++more) each->NoteOn(note + more, 1.0f);
        }
        for (int j = 0; j < samples; ++j) {
          const float old = synth.Next(patch).left;
          if (both) differs = std::max(differs, std::abs(old - fresh.Next(patch).left));
        }
      }
    };
    play(false, 12);
    synth.Silence();
    play(true, 12);
    EXPECT_LT(differs, 1e-5f);
  }
}

TEST_F(OneVoiceTest, NothingClicks) {
  patch.operators[0].contour.sustain = 1.0f;
  patch.glide_s = 0.03f;
  for (const VoiceMode mode : {VoiceMode::kMono, VoiceMode::kLegato}) {
    synth.Silence();
    Use(mode);
    Settle(48);
    synth.NoteOn(60, 1.0f);
    auto out = Render(patch, 0.1f);
    const float steady = LargestStep({out.end() - 1200, out.end()});
    synth.NoteOff(60);
    for (float sample : Render(patch, 0.1f)) out.push_back(sample);
    EXPECT_LT(LargestStep(out), 1.2f * steady);
  }
}

TEST_F(SynthTest, TakingOverAVoiceDoesNotClick) {
  Patch patch = plain;
  patch.operators[0].level = 1.0f;
  patch.operators[1].level = 0.3f;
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

TEST_F(SynthTest, MovingAnythingDoesNotClick) {
  Patch start = plain;
  start.operators[0].level = 1.0f;
  start.operators[1].level = start.operators[2].level = start.operators[3].level = 0.3f;
  std::vector<std::pair<const char*, Patch>> moves;
  const auto add = [&](const char* name, auto change) {
    Patch moved = start;
    change(moved);
    moves.emplace_back(name, moved);
  };
  for (size_t a = 1; a < kAlgorithms.size(); ++a)
    add(kAlgorithms[a].name, [&](Patch& patch) { patch.algorithm = static_cast<int>(a); });
  add("ratio", [](Patch& patch) { patch.operators[1].coarse = 2.0f; });
  add("level", [](Patch& patch) { patch.operators[0].level = 0.0f; });
  add("depth", [](Patch& patch) { patch.operators[1].level = 0.0f; });
  add("feedback", [](Patch& patch) { patch.feedback = 0.5f; });
  add("tune", [](Patch& patch) { patch.tune_semitones = 5.0f; });
  for (size_t w = 1; w < kWaves.size(); ++w) {
    add(kWaves[w], [&](Patch& patch) { patch.operators[0].wave = static_cast<Wave>(w); });
    add(kWaves[w], [&](Patch& patch) { patch.operators[1].wave = static_cast<Wave>(w); });
  }
  const auto filtered = [](FilterChoice type) {
    return [=](Patch& patch) {
      patch.filter = type;
      patch.cutoff_hz = 300.0f;
    };
  };
  add("low-pass", filtered(FilterChoice::kLowPass));
  add("high-pass", filtered(FilterChoice::kHighPass));
  add("band-pass", filtered(FilterChoice::kBandPass));
  add("notches", filtered(FilterChoice::kNotches));
  add("distortion", [](Patch& patch) { patch.distortion = 0.4f; });
  add("clean sub", [](Patch& patch) {
    patch.algorithm = Named("4>3>2, 1");
    patch.clean_sub = true;
  });
  add("output", [](Patch& patch) { patch.level = 0.05f; });
  add("spread", [](Patch& patch) { patch.spread = 1.0f; });
  for (const auto& [name, moved] : moves) {
    for (int after = 0; after < 10; ++after) {
      synth.Silence();
      synth.NoteOn(45, 1.0f);
      auto out = Render(start, 0.2f + 0.0009f * static_cast<float>(after));
      const float before = LargestStep(out);
      out = {out.back()};
      for (float sample : Render(moved, 0.2f)) out.push_back(sample);
      const std::vector<float> settled(out.end() - 4800, out.end());
      EXPECT_LT(LargestStep(out), 1.6f * std::max(before, LargestStep(settled)))
          << name << " " << after;
    }
  }
}

TEST_P(WaveTest, SwitchingTheAlgorithmDoesNotClick) {
  Patch start = plain;
  const float ratios[] = {1.0f, 2.0f, 3.0f, 1.0f};
  for (size_t i = 0; i < kOperators; ++i) {
    start.operators[i].wave = wave;
    start.operators[i].coarse = ratios[i];
    start.operators[i].level = i == 0 ? 1.0f : 0.7f;
  }
  const int apart = Named("4, 3, 2, 1");
  for (int a = 0; a < static_cast<int>(kAlgorithms.size()); ++a) {
    for (const auto& [from, to] : {std::pair(apart, a), std::pair(a, apart)}) {
      Patch before = start, after = start;
      before.algorithm = from;
      after.algorithm = to;
      synth.Silence();
      synth.NoteOn(36, 1.0f);
      auto out = Render(before, 0.2f);
      const float first = LargestStep(out);
      out = {out.back()};
      for (float sample : Render(after, 0.2f)) out.push_back(sample);
      const float settled = LargestStep({out.end() - 4800, out.end()});
      EXPECT_LT(LargestStep(out), 2.0f * std::max(first, settled))
          << kAlgorithms[static_cast<size_t>(from)].name << " to "
          << kAlgorithms[static_cast<size_t>(to)].name;
    }
  }
}

// It would sit wherever in its cycle it was, which a speaker feels and nobody hears.
TEST_F(SynthTest, AnOperatorBroughtToAStopIsSilent) {
  Patch patch = plain;
  patch.operators[0].level = 1.0f;
  patch.lfo_1.ratio_1 = 2.0f;
  patch.swings[0] = {.hz = 1.0f, .shape = LfoShape::kSawDown, .run = LfoRun::kOnce};
  synth.NoteOn(60, 1.0f);
  EXPECT_LT(LargestStep(Render(patch, 1.5f)), 0.1f);
  EXPECT_LT(Peak(Render(patch, 0.5f)), 1e-4f);
}

TEST_F(SynthTest, TheTwoLfosAreRandomApart) {
  for (const int sync : {0, 14}) {
    Patch patch = plain;
    patch.algorithm = Named("4, 3, 2, 1");
    patch.operators[0].level = 0.5f;
    patch.swings[0] = patch.swings[1] = {.hz = 8.0f, .shape = LfoShape::kRandom};
    patch.swings[0].sync = patch.swings[1].sync = sync;
    patch.lfo_1.level_1 = 0.5f;
    patch.lfo_2.level_1 = -0.5f;  // Which takes away the same, were it the same.
    synth.Prepare(kRate);
    synth.Follow({}, patch);
    synth.NoteOn(69, 1.0f);
    float least = 1.0f, most = 0.0f;
    for (int i = 0; i < 40; ++i) {
      const float peak = Peak(Render(patch, 0.05f));
      least = std::min(least, peak);
      most = std::max(most, peak);
    }
    EXPECT_GT(most, 1.5f * least) << sync;
  }
}

TEST_F(SynthTest, TuneBendAndGlideMoveEveryOperator) {
  Patch patch = plain;
  patch.algorithm = Named("4, 3, 2, 1");
  patch.operators[0].level = patch.operators[1].level = 1.0f;
  patch.operators[1].coarse = 3.0f;
  const auto at = [&](float note) {
    return std::min(At(patch, Hz(note)), At(patch, 3.0f * Hz(note)));
  };
  synth.NoteOn(57, 1.0f);
  Render(patch, 0.1f);
  EXPECT_GT(at(57), kAudible);
  patch.tune_semitones = 3.0f;
  Render(patch, 0.2f);
  EXPECT_GT(at(60), kAudible);
  synth.Bend(2.0f);
  EXPECT_GT(at(62), kAudible);
  synth.NoteOff(57);
  Render(patch, 0.1f);
  patch.glide_s = 0.4f;
  synth.NoteOn(69, 1.0f);  // To 74, from 62.
  const auto start = Render(patch, 0.03f);
  EXPECT_GT(audio::testing::Tone(start, Hz(64), kRate), audio::testing::Tone(start, Hz(74), kRate));
  Render(patch, 1.0f);
  EXPECT_GT(at(74), kAudible);
}

TEST_F(SynthTest, EitherLfoMovesEachControlItIsRoutedTo) {
  Patch patch;
  for (Operator& op : patch.operators) op = {.level = 0.5f, .contour = {.sustain = 1.0f}};
  patch.operators[1].coarse = 2.0f;
  patch.feedback = patch.spread = 0.5f;
  patch.filter = FilterChoice::kLowPass;
  patch.cutoff_hz = 600.0f;
  patch.distortion = 0.5f;
  patch.tone_hz = 2000.0f;
  for (Swing& swing : patch.swings) swing.hz = 3.0f;
  const auto played = [&](const Patch& with) {
    synth = {};
    synth.Prepare(kRate);
    synth.NoteOn(50, 0.0f);  // To push the next out of the middle.
    synth.NoteOn(57, 1.0f);
    return Render(with, 0.3f);
  };
  const auto still = played(patch);
  for (const Route& route : kRoutes) {
    for (const Source& source : kSources) {
      Patch moved = patch;
      (moved.*source.depths).*route.depth = 0.5f * route.span;
      const auto out = played(moved);
      float apart = 0.0f;
      for (size_t i = 0; i < out.size(); ++i) apart = std::max(apart, std::abs(out[i] - still[i]));
      EXPECT_GT(apart, 0.05f * Peak(still)) << source.name << " to " << route.name;
    }
  }
}

TEST_F(SynthTest, TheTwoLfosKeepTheirOwnTime) {
  Patch patch = plain;
  patch.operators[0].level = 1.0f;
  patch.swings = {{{.hz = 2.0f, .shape = LfoShape::kSquare}, {.hz = 0.1f}}};
  // How many times it turns louder or quieter in a second and a half.
  const auto turns = [&] {
    synth.Silence();
    synth.NoteOn(81, 1.0f);
    Render(patch, 0.1f);
    int count = 0;
    bool loud = Peak(Render(patch, 0.01f)) > 0.05f;
    for (int i = 0; i < 150; ++i) {
      const bool now = Peak(Render(patch, 0.01f)) > 0.05f;
      count += now != loud;
      loud = now;
    }
    return count;
  };
  EXPECT_EQ(turns(), 0);
  patch.lfo_1.level_1 = 1.0f;
  EXPECT_EQ(turns(), 6);
  patch.lfo_1.level_1 = 0.0f;
  patch.lfo_2.level_1 = 1.0f;
  EXPECT_LE(turns(), 1);
}

class FilterTest : public SynthTest {
 protected:
  FilterTest() {
    patch.operators[0].level = 1.0f;
    patch.operators[0].wave = Wave::kSaw;
  }
  // How loud a harmonic of a note is, over what it is with the filter off.
  float Kept(int harmonic, int note = 45) {
    const float hz = static_cast<float>(harmonic) * Hz(static_cast<float>(note));
    const auto level = [&](const Patch& with) {
      synth.Silence();
      synth.NoteOn(note, 1.0f);
      Render(with, 0.1f);
      return At(with, hz);
    };
    Patch off = patch;
    off.filter = FilterChoice::kOff;
    return level(patch) / level(off);
  }
  Patch patch = plain;
};

TEST_F(FilterTest, EachTypeAndSlopeTakesAwayItsOwnPart) {
  patch.cutoff_hz = 880.0f;
  patch.key_track = patch.resonance = 0.0f;
  patch.slope = FilterSlope::k12;
  patch.filter = FilterChoice::kLowPass;
  EXPECT_GT(Kept(1), 0.8f);
  const float gentle = Kept(32);
  EXPECT_LT(gentle, 0.1f);
  patch.slope = FilterSlope::k24;
  EXPECT_LT(Kept(32), 0.2f * gentle);
  patch.filter = FilterChoice::kHighPass;
  EXPECT_LT(Kept(1), 0.02f);
  EXPECT_GT(Kept(64), 0.6f);
  patch.filter = FilterChoice::kBandPass;
  EXPECT_LT(Kept(1), 0.2f);
  EXPECT_GT(Kept(8), 0.6f);
  EXPECT_LT(Kept(64), 0.2f);
}

TEST_F(FilterTest, KeyTrackMovesTheCutoffWithTheNote) {
  patch.filter = FilterChoice::kLowPass;
  patch.cutoff_hz = 1000.0f;
  patch.key_track = 1.0f;
  EXPECT_NEAR(Kept(4, 36), Kept(4, 72), 0.05f);
  patch.key_track = 0.0f;
  EXPECT_GT(Kept(4, 36), 3.0f * Kept(4, 72));
}

// It would drone on, or stop with a click.
TEST_F(FilterTest, ASingingFilterStopsWithItsNote) {
  patch.filter = FilterChoice::kLowPass;
  patch.resonance = 1.0f;
  patch.operators[0].wave = Wave::kSine;  // With nothing up there itself.
  patch.operators[0].level = 0.3f;        // A loud one drowns it.
  patch.key_track = 0.0f;
  patch.cutoff_hz = 1000.0f;
  synth.NoteOn(45, 1.0f);
  Render(patch, 0.5f);
  float sung = 0.0f;  // In tune, but not to the hertz.
  for (float hz = 970.0f; hz < 1030.0f; ++hz) sung = std::max(sung, At(patch, hz));
  EXPECT_GT(sung, 0.5f * kAudible);
  const float step = LargestStep(Render(patch, 0.1f));
  synth.NoteOff(45);
  const auto end = Render(patch, 0.1f);
  EXPECT_LT(LargestStep(end), 1.2f * step);
  EXPECT_EQ(end.back(), 0.0f);
  EXPECT_EQ(Sounding(), 0);
}

// Drive and distortion lift the end of a release until it can be heard.
TEST_F(FilterTest, ADistortedNoteFadesToNothing) {
  patch.operators[0].contour.release_s = 0.3f;
  patch.drive_db = kDeepestDrive;
  patch.distortion = 1.0f;
  for (const FilterChoice filter :
       {FilterChoice::kOff, FilterChoice::kLowPass, FilterChoice::kNotches}) {
    patch.filter = filter;
    synth.Silence();
    synth.NoteOn(45, 1.0f);
    const float held = Peak(Render(patch, 0.2f));
    synth.NoteOff(45);
    std::vector<float> out;
    while (Sounding() > 0) out.push_back(synth.Next(patch).left);
    EXPECT_LT(Peak({out.end() - 50, out.end()}), 0.003f * held) << static_cast<int>(filter);
    // But not before its time.
    EXPECT_GT(Peak({out.begin() + 4800, out.begin() + 5800}), 0.1f * held);
  }
}

// A release shorter than what rings in the rest of the voice.
TEST_F(FilterTest, AShortReleaseLeavesNothingRinging) {
  patch.operators[0].contour.release_s = 0.005f;
  patch.filter = FilterChoice::kNotches;
  patch.cutoff_hz = 300.0f;
  patch.key_track = 0.0f;
  patch.resonance = 0.8f;
  const auto check = [&](int note, const char* what) {
    synth.Silence();
    synth.NoteOn(note, 1.0f);
    const float held = Peak(Render(patch, 0.3f));
    synth.NoteOff(note);
    std::vector<float> out;
    while (Sounding() > 0) out.push_back(synth.Next(patch).left);
    EXPECT_LT(Peak({out.end() - 5, out.end()}), 0.02f * held) << what;
  };
  check(40, "notches");
  patch.algorithm = Named("4>3>2, 1");
  patch.operators[1] = patch.operators[0];
  patch.operators[0].wave = Wave::kSine;
  patch.clean_sub = true;
  check(33, "clean sub");
}

// The right side's filters have a past of their own, which an LFO must not take away.
TEST_F(FilterTest, AnLfoTakingTheSpreadThroughTheMiddleClicksOnNeitherSide) {
  patch.operators[0].wave = Wave::kSine;
  patch.filter = FilterChoice::kNotches;
  patch.cutoff_hz = Hz(60);
  patch.resonance = 1.0f;
  patch.key_track = 0.0f;
  patch.lfo_1.spread = 1.0f;
  patch.swings[0] = {.hz = 10.0f};
  synth.NoteOn(60, 1.0f);
  Render(patch, 0.5f);
  for (const auto side : {&Frame::left, &Frame::right}) {
    const Synth now = synth;
    EXPECT_LT(LargestStep(Render(patch, 2.0f, side)), 0.02f);
    synth = now;
  }
}

// What was one side becomes two, and the new one has the old one's past.
TEST_F(FilterTest, OpeningTheSpreadUnderNotchesClicksOnNeitherSide) {
  patch.filter = FilterChoice::kNotches;
  patch.operators[0].wave = Wave::kSine;
  patch.distortion = 0.2f;
  patch.algorithm = Named("4, 3, 2, 1");
  patch.operators[1] = patch.operators[0];
  patch.clean_sub = true;
  Patch moved = patch;
  moved.spread = 1.0f;
  for (const auto side : {&Frame::left, &Frame::right}) {
    for (int after = 0; after < 10; ++after) {
      synth.Silence();
      synth.NoteOn(45, 1.0f);
      auto out = Render(patch, 0.2f + 0.0009f * static_cast<float>(after), side);
      const float before = LargestStep({out.end() - 4800, out.end()});
      out = {out.back()};
      for (float sample : Render(moved, 0.2f, side)) out.push_back(sample);
      const float settled = LargestStep({out.end() - 4800, out.end()});
      EXPECT_LT(LargestStep(out), 1.3f * std::max(before, settled)) << after;
    }
  }
}

TEST_F(FilterTest, AFreeVoiceKeepsNothingInWhatItGoesThrough) {
  patch.algorithm = Named("4, 3, 2, 1");
  patch.operators[1] = patch.operators[0];
  patch.distortion = 0.6f;
  patch.spread = 1.0f;
  patch.clean_sub = true;
  for (const FilterChoice filter : {FilterChoice::kLowPass, FilterChoice::kNotches}) {
    patch.filter = filter;
    synth.Prepare(kRate);
    synth.NoteOn(45, 1.0f);
    const auto first = Render(patch, 0.1f, &Frame::right);
    synth.NoteOff(45);
    Render(patch, 0.1f);
    ASSERT_EQ(Sounding(), 0);
    synth.NoteOn(45, 1.0f);
    EXPECT_EQ(Render(patch, 0.1f, &Frame::right), first) << static_cast<int>(filter);
  }
}

// The first operator is then all there is, and a filter that did nothing would look broken.
TEST_F(FilterTest, ACleanSubWithNothingElseHeardIsFilteredLikeAnyOther) {
  patch.filter = FilterChoice::kLowPass;
  patch.cutoff_hz = 300.0f;
  patch.distortion = 0.5f;
  synth.NoteOn(45, 1.0f);
  const auto without = Render(patch, 0.1f);
  patch.clean_sub = true;
  synth.Prepare(kRate);
  synth.NoteOn(45, 1.0f);
  EXPECT_EQ(Render(patch, 0.1f), without);
}

TEST_F(FilterTest, DrivingItHardIsAboutAsLoud) {
  patch.filter = FilterChoice::kLowPass;
  patch.cutoff_hz = 5000.0f;
  const auto loud = [&](float drive) {
    patch.drive_db = drive;
    synth.Silence();
    synth.NoteOn(45, 1.0f);
    Render(patch, 0.1f);
    float power = 0.0f;
    for (float sample : Render(patch, 0.5f)) power += sample * sample;
    return 10.0f * std::log10(power);
  };
  EXPECT_NEAR(loud(24.0f), loud(0.0f), 4.0f);
}

TEST_F(FilterTest, NotchesCutThreeHolesThatMoveTogether) {
  patch.filter = FilterChoice::kNotches;
  patch.key_track = 0.0f;
  patch.resonance = 0.5f;
  patch.cutoff_hz = 1100.0f;
  for (int hole : {10, 29, 73}) EXPECT_LT(Kept(hole), 0.1f) << hole;
  EXPECT_GT(Kept(1), 0.7f);
  EXPECT_GT(Kept(18), 0.2f);
  patch.cutoff_hz = 550.0f;
  EXPECT_LT(Kept(5), 0.1f);
  EXPECT_GT(Kept(1), 0.6f);
}

TEST_F(FilterTest, NotchesAreWideWithSpreadAndTheSubIsNot) {
  patch.algorithm = Named("4, 3, 2, 1");
  patch.operators[1] = patch.operators[0];
  patch.operators[0].wave = Wave::kSine;
  patch.filter = FilterChoice::kNotches;
  patch.distortion = 0.4f;
  patch.clean_sub = true;
  const auto apart = [&] {
    synth.Silence();
    synth.NoteOn(33, 1.0f);
    Render(patch, 0.1f);
    float most = 0.0f;
    for (int i = 0; i < 4800; ++i) {
      const Frame frame = synth.Next(patch);
      most = std::max(most, std::abs(frame.left - frame.right));
    }
    return most;
  };
  EXPECT_EQ(apart(), 0.0f);
  patch.spread = 0.6f;
  EXPECT_GT(apart(), kAudible);
  EXPECT_NEAR(At(patch, Hz(33), &Frame::left) / At(patch, Hz(33), &Frame::right), 1.0f, 0.05f);
}

// With all the rest of it at full tilt.
TEST_F(FilterTest, ACleanSubKeepsItsLevelAndItsShape) {
  patch.algorithm = Named("4, 3, 2, 1");
  patch.operators[0].wave = Wave::kSine;
  patch.filter = FilterChoice::kHighPass;
  patch.cutoff_hz = 2000.0f;
  patch.distortion = 1.0f;
  patch.clean_sub = true;
  synth.NoteOn(33, 1.0f);
  Render(patch, 0.1f);
  const float sub = At(patch, Hz(33));
  EXPECT_LT(At(patch, 3.0f * Hz(33)), 0.01f * sub);
  Patch bare = patch;
  bare.filter = FilterChoice::kOff;
  bare.distortion = 0.0f;
  bare.clean_sub = false;
  bare.algorithm = Named("4>3>2>1");  // Which hears it alone.
  EXPECT_NEAR(At(bare, Hz(33)), sub, 0.02f * sub);
  // The rest makes way.
  patch.operators[0].level = 0.0f;
  patch.operators[1] = {.level = 1.0f, .contour = {.sustain = 1.0f}, .wave = Wave::kSaw};
  patch.filter = FilterChoice::kOff;
  Render(patch, 0.1f);
  EXPECT_LT(At(patch, Hz(33)), 0.15f * sub);
  EXPECT_GT(At(patch, 9.0f * Hz(33)), 0.02f * sub);
}

// Two of nearly the same pitch would beat, and the floor would come and go.
TEST_F(FilterTest, TheRestLeavesTheFundamentalToACleanSubHoweverHighTheNote) {
  patch.algorithm = Named("4, 3, 2, 1");
  patch.operators[1] = patch.operators[0];
  patch.operators[0].wave = Wave::kSine;
  patch.distortion = 0.6f;
  patch.clean_sub = true;
  for (int note : {33, 45, 57}) {
    const auto fundamental = [&] {
      synth.Prepare(kRate);
      synth.NoteOn(note, 1.0f);
      Render(patch, 0.2f);
      return At(patch, Hz(static_cast<float>(note)));
    };
    patch.operators[0].level = 1.0f;
    const float sub = fundamental();
    patch.operators[0].level = 0.0f;
    EXPECT_LT(fundamental(), 0.15f * sub) << note;
  }
}

TEST_F(FilterTest, WhatACleanSubLeavesIsAsLoudAsWithoutIt) {
  const float hz = 9.0f * Hz(33);
  synth.NoteOn(33, 1.0f);
  Render(patch, 0.1f);
  const float alone = At(patch, hz);
  patch.algorithm = Named("4>3>2, 1");
  std::swap(patch.operators[0], patch.operators[1]);
  patch.clean_sub = true;
  Render(patch, 0.2f);
  EXPECT_NEAR(At(patch, hz) / alone, 1.0f, 0.1f);
}

TEST_F(FilterTest, DistortionFollowsTheFilter) {
  patch.filter = FilterChoice::kLowPass;
  patch.cutoff_hz = 300.0f;
  const auto ninth = [&] {
    synth.Silence();
    synth.NoteOn(45, 1.0f);
    Render(patch, 0.1f);
    return At(patch, 9.0f * Hz(45));
  };
  const float before = ninth();
  patch.distortion = 1.0f;
  const float after = ninth();
  EXPECT_GT(after, 5.0f * before);
  patch.tone_hz = 200.0f;
  EXPECT_LT(ninth(), 0.2f * after);
}

TEST_F(SynthTest, AnLfoThatRunsWithTheNoteStartsEachTheSame) {
  Patch patch = plain;
  patch.operators[0].level = 0.6f;
  patch.lfo_1.level_1 = 0.4f;
  const auto starts = [&](LfoRun run) {
    patch.swings[0] = {.hz = 1.7f, .shape = LfoShape::kSawDown, .run = run};
    std::vector<float> peaks;
    for (int note = 0; note < 5; ++note) {
      synth.NoteOn(57, 1.0f);
      Render(patch, 0.02f);
      peaks.push_back(Peak(Render(patch, 0.03f)));
      Render(patch, 0.2f);
      synth.NoteOff(57);
      Render(patch, 0.13f);
    }
    const auto [least, most] = std::ranges::minmax(peaks);
    return most / least;
  };
  EXPECT_GT(starts(LfoRun::kFree), 1.5f);
  EXPECT_LT(starts(LfoRun::kNote), 1.02f);
  EXPECT_LT(starts(LfoRun::kOnce), 1.02f);
}

TEST_F(SynthTest, ASyncedLfoOutranksTheSongOnlyWhenANoteRunsIt) {
  for (size_t lfo = 0; lfo < kSources.size(); ++lfo) {
    for (const LfoRun run : {LfoRun::kFree, LfoRun::kNote, LfoRun::kOnce}) {
      Patch patch = plain;
      patch.operators[0].level = 0.6f;
      (lfo == 0 ? patch.lfo_1 : patch.lfo_2).level_1 = 0.4f;
      patch.swings[lfo] = {.hz = 7.0f, .shape = LfoShape::kSawDown, .run = run};
      patch.swings[lfo].sync = 3;  // A bar.
      const auto starts = [&](double position) {
        synth.Prepare(kRate);
        synth.NoteOn(57, 1.0f);
        float peak = 0.0f;
        for (int block = 0; block < 10; ++block) {
          synth.Follow({.bpm = 120.0, .position = position + 0.02 * block}, patch);
          const auto out = Render(patch, 0.01f);
          if (block >= 5) peak = std::max(peak, Peak(out));
        }
        return peak;
      };
      const float early = starts(0.0);
      const float late = starts(3.5);
      if (run == LfoRun::kFree) {
        EXPECT_GT(early, 2.0f * late) << lfo;
      } else {
        EXPECT_NEAR(late / early, 1.0f, 0.02f) << lfo << " " << static_cast<int>(run);
      }
    }
  }
}

TEST_F(SynthTest, AnLfoThatRunsOnceHolds) {
  Patch patch = plain;
  patch.operators[0].level = 0.6f;
  patch.lfo_1.level_1 = 0.4f;
  patch.swings[0] = {.hz = 5.0f, .shape = LfoShape::kSawDown, .run = LfoRun::kOnce};
  synth.NoteOn(57, 1.0f);
  const float start = Peak(Render(patch, 0.05f));
  Render(patch, 0.3f);
  const float held = Peak(Render(patch, 0.1f));
  EXPECT_LT(held, 0.3f * start);
  for (int i = 0; i < 5; ++i) EXPECT_NEAR(Peak(Render(patch, 0.1f)), held, 0.02f * held);
}

TEST_F(SynthTest, AChordFansOutAndBothSidesAreTheSameWithoutSpread) {
  Patch patch = plain;
  patch.operators[0].level = 1.0f;
  for (int note : {48, 55, 64}) synth.NoteOn(note, 1.0f);
  for (int i = 0; i < 1000; ++i) {
    const Frame frame = synth.Next(patch);
    ASSERT_EQ(frame.left, frame.right);
  }
  patch.spread = 1.0f;
  Render(patch, 0.1f);
  const auto side = [&](float note) {
    return At(patch, Hz(note), &Frame::right) / At(patch, Hz(note));
  };
  EXPECT_NEAR(side(48), 1.0f, 0.01f);
  EXPECT_LT(side(55), 0.7f);
  EXPECT_GT(side(64), 1.4f);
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
      patch.algorithm = static_cast<int>(random() % kAlgorithms.size());
      for (Operator& op : patch.operators) {
        op.coarse = static_cast<float>(random() % 17);
        op.fine = along(0, 1);
        op.level = along(0, 1);
      }
      patch.feedback = along(0, 1);
      patch.level = 1.0f;
      patch.spread = along(0, 1);
      patch.filter = static_cast<FilterChoice>(random() % 5);
      patch.slope = static_cast<FilterSlope>(random() % 2);
      patch.cutoff_hz = along(20, 20000);
      patch.resonance = along(0, 1);
      patch.drive_db = along(0, 24);
      patch.distortion = along(0, 1);
      patch.tone_hz = along(20, 20000);
      patch.clean_sub = random() % 2 != 0;
      for (Swing& swing : patch.swings) swing.run = static_cast<LfoRun>(random() % 3);
      for (const Source& source : kSources)
        for (const Route& route : kRoutes)
          (patch.*source.depths).*route.depth = along(-route.span, route.span);
      synth.NoteOn(static_cast<int>(random() % 128), along(0, 1));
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

TEST_F(SynthTest, SilenceStopsDeadAndReleasingAllFades) {
  Patch patch = plain;
  patch.operators[0].level = 1.0f;
  for (int note : {60, 64, 67}) synth.NoteOn(note, 1.0f);
  Render(patch, 0.1f);
  Synth other = synth;
  synth.ReleaseAll();
  EXPECT_GT(Peak(Render(patch, 0.005f)), 0.01f);
  Render(patch, 0.1f);
  EXPECT_EQ(Sounding(), 0);
  other.Silence();
  EXPECT_EQ(other.Next(patch).left, 0.0f);
}

}  // namespace
}  // namespace billionaire
