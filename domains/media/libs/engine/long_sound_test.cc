#include "domains/media/libs/engine/long_sound.h"

#include <fcntl.h>
#include <gtest/gtest.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <memory>
#include <string>
#include <system_error>
#include <thread>

#include "domains/media/libs/engine/sound_file.h"
#include "domains/media/libs/engine/testing/wav.h"

namespace engine {
namespace {

constexpr int kPiece = LongSound::kPiece;

// Each sample is its place.
LongSound Counting(std::int64_t samples) {
  return LongSound(samples, 1, [](std::int64_t first, juce::AudioBuffer<float>& to) {
    for (int i = 0; i < to.getNumSamples(); ++i) to.setSample(0, i, static_cast<float>(first + i));
    return true;
  });
}

TEST(LongSoundTest, HasOnlyThePiecesThatWereReadAndKept) {
  auto sound = Counting(2 * kPiece + 5);
  ASSERT_EQ(sound.pieces(), 3);
  for (const int piece : {0, 1, 2}) EXPECT_EQ(sound.Get(piece), nullptr);
  sound.Read(0);
  sound.Read(2);
  EXPECT_EQ(sound.Get(1), nullptr);
  ASSERT_NE(sound.Get(2), nullptr);
  EXPECT_EQ(sound.Get(2)->getNumSamples(), 5);
  EXPECT_EQ(sound.Get(2)->getSample(0, 4), static_cast<float>(2 * kPiece + 4));
  sound.Keep({1, 2});
  EXPECT_FALSE(sound.Has(0));
  EXPECT_FALSE(sound.Has(1));  // That it may stay doesn't read it.
  EXPECT_TRUE(sound.Has(2));
}

TEST(LongSoundTest, WhatCannotBeReadIsTriedAgainOnlyOnceItWasLetGo) {
  int tries = 0;
  LongSound sound(10, 2, [&](std::int64_t, juce::AudioBuffer<float>&) { return ++tries == 2; });
  for (int i = 0; i < 2; ++i) EXPECT_FALSE(sound.Read(0));
  EXPECT_EQ(tries, 1);
  EXPECT_TRUE(sound.Has(0));
  EXPECT_EQ(sound.Get(0), nullptr);
  sound.Keep({});
  EXPECT_TRUE(sound.Read(0));
  EXPECT_NE(sound.Get(0), nullptr);
}

TEST(LongSoundTest, APieceStaysForAWhile) {
  auto sound = Counting(kPiece);
  sound.Read(0);
  sound.Keep({}, std::chrono::hours(1));
  EXPECT_TRUE(sound.Has(0));
  std::this_thread::sleep_for(std::chrono::milliseconds(2));
  sound.Keep({0}, std::chrono::milliseconds(1));
  sound.Keep({}, std::chrono::hours(1));
  EXPECT_TRUE(sound.Has(0));
  std::this_thread::sleep_for(std::chrono::milliseconds(2));
  sound.Keep({}, std::chrono::milliseconds(1));
  EXPECT_FALSE(sound.Has(0));
}

// Or a sound would be lacking as its block begins, and there as it ends, and click.
TEST(LongSoundTest, WhatComesMeanwhileIsNotThereYet) {
  auto sound = Counting(kPiece);
  const auto moment = LongSound::Now();
  sound.Read(0);
  EXPECT_EQ(sound.Get(0, moment), nullptr);
  EXPECT_NE(sound.Get(0, LongSound::Now()), nullptr);
}

// The sanitizers say if one goes too early.
TEST(LongSoundTest, APieceStaysWhileItIsInUse) {
  constexpr int kPieces = 8;
  auto sound = Counting(kPieces * kPiece);
  std::atomic<bool> ends = false;
  std::atomic<int> heard = 0;
  std::thread plays([&] {
    for (int i = 0; !ends; i = (i + 1) % kPieces) {
      const LongSound::Use use(&sound);
      const auto* const piece = sound.Get(i);
      if (piece == nullptr) continue;
      for (const int at : {0, kPiece - 1})
        if (piece->getSample(0, at) != static_cast<float>(i * kPiece + at)) heard = -1000000;
      ++heard;
    }
  });
  for (int i = 0; i < 2000 || heard == 0; ++i) {
    sound.Read(i % kPieces);
    sound.Keep({i % kPieces, (i + 1) % kPieces});
  }
  ends = true;
  plays.join();
  EXPECT_GT(heard, 0);
}

class InPiecesTest : public ::testing::TestWithParam<int> {
 protected:
  InPiecesTest() {
    folder.createDirectory();
    juce::AudioBuffer<float> audio(2, 3 * kPiece + 1234);
    juce::Random random(1);
    for (int c = 0; c < 2; ++c)
      for (int i = 0; i < audio.getNumSamples(); ++i)
        audio.setSample(c, i, random.nextFloat() - 0.5f);
    testing::WriteSound(file, audio, GetParam());
  }
  ~InPiecesTest() override { folder.deleteRecursively(); }

  const juce::File folder = juce::File(::testing::TempDir()).getChildFile("in_pieces");
  const juce::File file = folder.getChildFile("Long.wav");
};

TEST_P(InPiecesTest, HasTheSameSamplesAsWhenItIsWhole) {
  juce::String error;
  const auto whole = ReadRecording(file, 48000, error),
             parts = ReadRecording(file, 48000, error, 0);
  ASSERT_TRUE(whole && parts) << error;
  ASSERT_EQ(whole->pieces, nullptr);
  ASSERT_NE(parts->pieces, nullptr);
  EXPECT_EQ(parts->audio.getNumSamples(), 0);
  ASSERT_EQ(parts->samples(), whole->samples());
  EXPECT_EQ(parts->round, whole->round);
  ASSERT_EQ(parts->seam.getNumSamples(), whole->seam.getNumSamples());
  auto& sound = *parts->pieces;
  for (std::int64_t i = sound.pieces(); --i >= 0;) {  // In any order.
    sound.Read(i);
    const auto& piece = *sound.Get(i);
    for (int c = 0; c < 2; ++c)
      for (int n = 0; n < piece.getNumSamples(); ++n)
        ASSERT_EQ(piece.getSample(c, n),
                  whole->audio.getSample(c, static_cast<int>(i) * kPiece + n))
            << i << " " << n;
  }
}

// Or an export would be silent there, and say nothing.
TEST_P(InPiecesTest, CannotReadAFileThatIsGoneOrCut) {
  juce::String error;
  const auto parts = ReadRecording(file, 48000, error, 0);
  ASSERT_NE(parts, nullptr) << error;
  EXPECT_TRUE(parts->pieces->Read(0));
  {
    juce::FileOutputStream cut(file);
    cut.setPosition(file.getSize() / 2);
    ASSERT_TRUE(cut.truncate().wasOk());
  }
  EXPECT_FALSE(parts->pieces->Read(parts->pieces->pieces() - 1));
  file.deleteFile();
  EXPECT_FALSE(parts->pieces->Read(1));
}

#if JUCE_LINUX
// JUCE has silence there, and says nothing.
TEST_P(InPiecesTest, SaysWhenTheDiskFails) {
  juce::String error;
  const auto parts = ReadRecording(file, 48000, error, 0);
  ASSERT_NE(parts, nullptr) << error;
  const int folder_fd = open("/", O_RDONLY | O_DIRECTORY);  // Which can't be read from.
  int found = 0;
  for (const auto& each : std::filesystem::directory_iterator("/proc/self/fd")) {
    std::error_code gone;
    if (std::filesystem::read_symlink(each, gone).string() == file.getFullPathName().toStdString())
      found += dup2(folder_fd, std::stoi(each.path().filename())) >= 0;
  }
  ASSERT_EQ(found, 1);
  EXPECT_FALSE(parts->pieces->Read(1));
  close(folder_fd);
}
#endif

INSTANTIATE_TEST_SUITE_P(Rates, InPiecesTest, ::testing::Values(48000, 44100, 96000));

}  // namespace
}  // namespace engine
