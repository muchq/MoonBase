#include "domains/media/apps/multienvelope/bank.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

namespace multienvelope {
namespace {

constexpr float kRate = 1000.0f;
constexpr size_t kFirstLfo = kEnvelopes;
constexpr int kQuarter = 8;  // Of audio::kNoteLengths.

class BankTest : public ::testing::Test {
 protected:
  BankTest() {
    bank.Prepare(kRate);
    // Straight lines, to count on: up in 0.1 s, down to a half in 0.1 s, and out in 0.2 s.
    for (auto& envelope : patch.envelopes)
      envelope.adsr = {.attack_s = 0.1f,
                       .decay_s = 0.1f,
                       .sustain = 0.5f,
                       .release_s = 0.2f,
                       .attack_bend = 0.0f,
                       .decay_bend = 0.0f,
                       .release_bend = 0.0f};
    for (size_t i = 0; i < kEnvelopes; ++i) shapes[i] = Shape{{0.0f, 1.0f}, {1.0f, 0.0f}};
  }

  // One output, over a block of this many samples.
  std::vector<float> Play(size_t output, int samples, std::optional<double> position = {}) {
    bank.StartBlock(patch, shapes, {.bpm = 120.0, .position = position});
    std::vector<float> out;
    for (int i = 0; i < samples; ++i) out.push_back(bank.Next()[output]);
    return out;
  }
  void Strike(int note = 60) {
    bank.StartBlock(patch, shapes, {});
    bank.NoteOn(note);
  }

  Patch patch;
  Shapes shapes;
  Bank bank;
};

TEST_F(BankTest, WithNoKeysEveryEnvelopeRestsAndEveryLfoRuns) {
  bank.StartBlock(patch, shapes, {});
  Levels low{}, high{};
  for (int i = 0; i < 2000; ++i) {
    const auto& now = bank.Next();
    for (size_t out = 0; out < kOutputs; ++out) {
      low[out] = std::min(low[out], now[out]);
      high[out] = std::max(high[out], now[out]);
    }
  }
  for (size_t out = 0; out < kEnvelopes; ++out) EXPECT_EQ(high[out], 0.0f) << out;
  for (size_t out = kFirstLfo; out < kOutputs; ++out) {
    EXPECT_NEAR(low[out], -1.0f, 1e-3f) << out;
    EXPECT_NEAR(high[out], 1.0f, 1e-3f) << out;
  }
}

TEST_F(BankTest, ANoteStrikesEveryEnvelopeOnItsSample) {
  Play(0, 10);
  Strike();
  bank.StartBlock(patch, shapes, {});
  for (int i = 0; i < 100; ++i) {
    const auto now = bank.Next();
    for (size_t out = 0; out < kEnvelopes; ++out)
      ASSERT_NEAR(now[out], static_cast<float>(i) / 100.0f, 1e-4f) << i;
  }
}

TEST_F(BankTest, AnEnvelopeHoldsUntilTheLastKeyIsUp) {
  Strike(60);
  bank.NoteOn(64);
  EXPECT_NEAR(Play(0, 1000).back(), 0.5f, 1e-4f);
  bank.NoteOff(60);
  EXPECT_NEAR(Play(0, 1000).back(), 0.5f, 1e-4f);
  bank.NoteOff(61);  // Never down.
  EXPECT_NEAR(Play(0, 1000).back(), 0.5f, 1e-4f);
  bank.NoteOff(64);
  const auto out = Play(0, 300);
  EXPECT_NEAR(out[100], 0.25f, 1e-3f);
  EXPECT_EQ(out.back(), 0.0f);
}

TEST_F(BankTest, EverythingOffLetsGoOfEveryKey) {
  Strike(60);
  bank.NoteOn(64);
  Play(0, 1000);
  bank.ReleaseAll();
  EXPECT_EQ(Play(0, 300).back(), 0.0f);
  // No key is still counted as down.
  Strike(67);
  Play(0, 1000);
  bank.NoteOff(67);
  EXPECT_EQ(Play(0, 300).back(), 0.0f);
}

TEST_F(BankTest, AnEnvelopeCanStartAgainForEveryNoteOrOnlyForTheFirst) {
  for (auto& envelope : patch.envelopes) envelope.custom = true;
  patch.envelopes[0].every_note = true;
  patch.envelopes[1].every_note = false;
  Strike(60);
  bank.StartBlock(patch, shapes, {});
  for (int i = 0; i < 500; ++i) bank.Next();
  bank.NoteOn(64);
  const auto overlapping = bank.Next();
  EXPECT_EQ(overlapping[0], 1.0f);
  EXPECT_NEAR(overlapping[1], 0.5f, 0.01f);
  bank.NoteOff(60);
  bank.NoteOff(64);
  bank.NoteOn(67);
  EXPECT_EQ(bank.Next()[1], 1.0f) << "With no key down, the next is a first";
}

TEST_F(BankTest, ADrawnEnvelopeLastsAsLongAsItIsSet) {
  patch.envelopes[2].custom = true;
  patch.envelopes[2].length_s = 0.4f;
  Strike();
  const auto out = Play(2, 500);
  EXPECT_EQ(out[0], 1.0f);
  EXPECT_NEAR(out[200], 0.5f, 1e-3f);
  EXPECT_EQ(out[401], 0.0f);
  EXPECT_NEAR(Play(3, 1).back(), 0.5f, 1e-3f) << "The next one still plays its ADSR";
}

TEST_F(BankTest, AnAmountTurnsAnOutputDown) {
  patch.envelopes[0].amount = 0.25f;
  patch.lfos[0].amount = 0.5f;
  Strike();
  EXPECT_NEAR(Play(0, 1000).back(), 0.125f, 1e-4f);
  const auto swing = Play(kFirstLfo, 2000);
  EXPECT_NEAR(*std::ranges::max_element(swing), 0.5f, 1e-3f);
  EXPECT_NEAR(*std::ranges::min_element(swing), -0.5f, 1e-3f);
}

TEST_F(BankTest, AnAmountThatMovesNeverSteps) {
  Strike();
  Play(0, 1000);
  patch.envelopes[0].amount = 0.0f;
  const auto out = Play(0, 200);
  float step = 0.0f, last = 0.5f;
  for (const float sample : out) {
    step = std::max(step, std::abs(sample - last));
    last = sample;
  }
  EXPECT_LT(step, 0.15f);
  EXPECT_NEAR(out.back(), 0.0f, 1e-3f);
}

TEST_F(BankTest, AnEnvelopeUpsideDownRestsAtTheTop) {
  patch.envelopes[0].upside_down = true;
  patch.envelopes[0].amount = 0.5f;
  EXPECT_EQ(Play(0, 10).back(), 1.0f);
  Strike();
  const auto out = Play(0, 1000);
  EXPECT_NEAR(out[100], 0.5f, 1e-3f);  // Down by its amount at the top of the attack.
  EXPECT_NEAR(out.back(), 0.75f, 1e-3f);
}

TEST_F(BankTest, AnLfoSetOneWayStaysAboveNothing) {
  patch.lfos[1].one_way = true;
  const auto out = Play(kFirstLfo + 1, 2000);
  EXPECT_NEAR(*std::ranges::min_element(out), 0.0f, 1e-3f);
  EXPECT_NEAR(*std::ranges::max_element(out), 1.0f, 1e-3f);
}

TEST_F(BankTest, EachLfoHasItsOwnSettingsAndShape) {
  patch.lfos[0] = {.wave = Wave::kSine, .hz = 1.0f};
  patch.lfos[1] = {.wave = Wave::kSquare, .hz = 2.0f};
  patch.lfos[2] = {.wave = Wave::kCustom, .hz = 1.0f};
  shapes[kFirstLfo + 2] = Shape{{0.0f, 0.75f}, {1.0f, 0.75f}};
  bank.StartBlock(patch, shapes, {});
  for (int i = 0; i < 249; ++i) bank.Next();
  EXPECT_NEAR(bank.Next()[kFirstLfo], 1.0f, 1e-3f);
  for (int i = 0; i < 124; ++i) bank.Next();
  const auto now = bank.Next();
  EXPECT_NEAR(now[kFirstLfo + 1], -1.0f, 0.01f);  // Half way through its second half.
  EXPECT_EQ(now[kFirstLfo + 2], 0.5f);
}

TEST_F(BankTest, ANoteStartsOnlyTheLfosThatRunFromNotes) {
  patch.lfos[0].run = audio::LfoRun::kFree;
  patch.lfos[1].run = audio::LfoRun::kNote;
  patch.lfos[2].run = audio::LfoRun::kOnce;
  Play(0, 333);
  bank.NoteOn(60);
  bank.Next();
  EXPECT_NEAR(bank.phase(0), 0.334f, 1e-3f);
  EXPECT_NEAR(bank.phase(1), 0.001f, 1e-4f);
  EXPECT_NEAR(bank.phase(2), 0.001f, 1e-4f);
  Play(0, 2000);
  EXPECT_NEAR(bank.phase(2), 1.0f, 1e-4f) << "Once round, and there it stays";
}

TEST_F(BankTest, AnLfoInTimeIsWhereTheSongIsWhateverTheBlocks) {
  patch.lfos[0].sync = kQuarter;  // Half a second at 120.
  const auto through = Play(kFirstLfo, 700, 4.0);
  bank.Reset();
  // From half a quarter note later, in blocks of 7.
  std::vector<float> later;
  for (int at = 0; at < 448; at += 7) {
    const auto block = Play(kFirstLfo, 7, 4.5 + at * 0.002);
    later.insert(later.end(), block.begin(), block.end());
  }
  for (size_t i = 0; i < later.size(); ++i) ASSERT_NEAR(later[i], through[250 + i], 1e-3f) << i;
}

TEST_F(BankTest, ChaosInTimePlaysTheSameFromTheSamePlaceInTheSong) {
  patch.lfos[0] = {.wave = Wave::kChaos, .sync = kQuarter};
  const auto play = [&] {
    std::vector<float> out;
    for (int block = 0; block < 10; ++block) {
      const auto part = Play(kFirstLfo, 100, 16.0 + block * 0.2);
      out.insert(out.end(), part.begin(), part.end());
    }
    return out;
  };
  const auto first = play();
  EXPECT_NE(Play(kFirstLfo, 1000, 18.0), first) << "Playing on, it goes on";
  EXPECT_EQ(play(), first);
  // And after the song has stopped.
  Play(kFirstLfo, 100);
  EXPECT_EQ(play(), first);
}

TEST_F(BankTest, ASongThatOnlyPlaysOnStartsNothingAgain) {
  patch.lfos[0] = {.wave = Wave::kChaos, .sync = kQuarter};
  const auto whole = Play(kFirstLfo, 1000, 16.0);
  bank.Reset();
  std::vector<float> parts;
  for (int at = 0; at < 1000; at += 50) {
    const auto block = Play(kFirstLfo, 50, 16.0 + at * 0.002);
    parts.insert(parts.end(), block.begin(), block.end());
  }
  EXPECT_EQ(parts, whole);
}

TEST_F(BankTest, ChaosAtARateOfItsOwnTakesNoNoticeOfTheSong) {
  patch.lfos[0] = {.wave = Wave::kChaos, .hz = 2.0f};
  const auto first = Play(kFirstLfo, 1000, 16.0);
  EXPECT_NE(Play(kFirstLfo, 1000, 16.0), first);
}

TEST_F(BankTest, AResetPutsEverythingBackAtOnce) {
  patch.lfos[1].wave = Wave::kRandom;
  patch.lfos[2].wave = Wave::kChaos;
  const auto play = [&] {
    bank.StartBlock(patch, shapes, {});
    bank.NoteOn(60);
    std::vector<Levels> out;
    for (int i = 0; i < 777; ++i) out.push_back(bank.Next());
    return out;
  };
  const auto first = play();
  bank.Reset();
  bank.StartBlock(patch, shapes, {});
  EXPECT_EQ(bank.Next()[0], 0.0f);
  bank.Reset();
  EXPECT_EQ(play(), first);
}

TEST_F(BankTest, SaysWhereEachIsForAPicture) {
  EXPECT_LT(bank.place(0), 0.0f);
  Strike();
  Play(0, 150);
  EXPECT_NEAR(bank.place(0), 1.5f, 1e-2f);
  EXPECT_NEAR(bank.phase(0), 0.15f, 1e-3f);
  EXPECT_EQ(bank.playing(0).shape.hold(), 2);
  EXPECT_FLOAT_EQ(bank.playing(0).seconds, 0.4f);
}

TEST_F(BankTest, AnyNoteNumberIsSafe) {
  Strike();
  for (const int note : {-1, 127, 128, 100'000}) {
    bank.NoteOn(note);
    bank.NoteOff(note);
  }
  bank.NoteOff(60);
  EXPECT_EQ(Play(0, 300).back(), 0.0f);
}


TEST_F(BankTest, AnLfoThatPlaysOnceWaitsForANote) {
  patch.lfos[0].run = audio::LfoRun::kOnce;
  patch.lfos[0].wave = Wave::kSawUp;
  for (const float level : Play(kFirstLfo, 300)) ASSERT_NEAR(level, 1.0f, 1e-3f);
  bank.NoteOn(60);
  bank.Next();
  EXPECT_NEAR(bank.phase(0), 0.001f, 1e-4f);
  bank.Reset();
  for (const float level : Play(kFirstLfo, 300)) ASSERT_NEAR(level, 1.0f, 1e-3f);
}

// All sound off can come anywhere in a block.
TEST_F(BankTest, SilencedInTheMiddleOfABlockAnLfoKeepsItsTime) {
  patch.lfos[0].sync = kQuarter;  // Half a second at 120.
  patch.lfos[0].hz = 0.1f;
  patch.lfos[0].run = audio::LfoRun::kNote;
  Play(kFirstLfo, 10, 0.0);
  bank.Reset();
  bank.NoteOn(60);
  for (int i = 0; i < 250; ++i) bank.Next();
  EXPECT_NEAR(bank.phase(0), 0.5f, 1e-3f);
}

TEST_F(BankTest, ASongThatJumpsLeavesWhatANoteStartedAlone) {
  Bank other;
  other.Prepare(kRate);
  for (auto& lfo : patch.lfos) {
    lfo.sync = kQuarter;
    lfo.wave = Wave::kChaos;
  }
  patch.lfos[0].run = audio::LfoRun::kNote;
  patch.lfos[1].run = audio::LfoRun::kOnce;
  const auto play = [&](Bank& played, double position) {
    played.StartBlock(patch, shapes, {.bpm = 120.0, .position = position});
    if (position == 0.0) played.NoteOn(60);
    std::vector<float> out;
    for (int i = 0; i < 100; ++i) {
      const auto& levels = played.Next();
      out.insert(out.end(), {levels[kFirstLfo], levels[kFirstLfo + 1]});
    }
    return out;
  };
  play(bank, 0.0);
  play(other, 0.0);
  EXPECT_EQ(play(bank, 32.0), play(other, 0.2)) << "One jumped, and the other played on";
}

TEST_F(BankTest, SaysWhereEveryOutputRests) {
  patch.envelopes[1].upside_down = true;
  patch.envelopes[2].custom = true;
  patch.envelopes[2].amount = 0.5f;
  shapes[2] = Shape{{0.0f, 0.0f}, {1.0f, 0.75f}};
  patch.envelopes[3].custom = true;
  patch.envelopes[3].upside_down = true;
  shapes[3] = Shape{{0.0f, 0.0f}, {1.0f, 0.75f}};
  patch.lfos[1].one_way = true;
  Strike();
  Play(0, 2000);  // Wherever they are now.
  const Levels rest = bank.Rest();
  EXPECT_EQ(rest[0], 0.0f);
  EXPECT_EQ(rest[1], 1.0f);
  EXPECT_EQ(rest[2], 0.375f);
  EXPECT_EQ(rest[3], 0.25f);
  for (size_t i = kFirstLfo; i < kOutputs; ++i) EXPECT_EQ(rest[i], 0.0f);
}
}  // namespace
}  // namespace multienvelope
