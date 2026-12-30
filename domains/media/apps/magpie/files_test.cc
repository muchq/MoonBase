#include "domains/media/apps/magpie/files.h"

#include <gtest/gtest.h>

#include <cmath>
#include <fstream>
#include <iterator>
#include <limits>
#include <random>
#include <string>
#include <vector>

#include "domains/media/apps/magpie/testing.h"

namespace magpie {
namespace {

using testing::Aiff;
using testing::Bytes;
using testing::Format;
using testing::Wav;

const std::vector<float> kSound{0.0f, 0.5f, -0.5f, 0.25f, -1.0f, 0.125f, 0.75f, -0.25f};

void ExpectSound(const Decoded& decoded, float within, const std::string& what) {
  EXPECT_EQ(decoded.problem, "") << what;
  ASSERT_EQ(decoded.samples.left.size(), kSound.size()) << what;
  EXPECT_TRUE(decoded.samples.right.empty()) << what;
  EXPECT_EQ(decoded.samples.rate, 48000.0f) << what;
  for (size_t i = 0; i < kSound.size(); ++i)
    EXPECT_NEAR(decoded.samples.left[i], kSound[i], within) << what << i;
}

TEST(FilesTest, EveryKindOfSampleIsRead) {
  for (size_t bytes : {1u, 2u, 3u, 4u}) {
    const float step = std::exp2(1.0f - 8.0f * static_cast<float>(bytes));
    const Format format{.bytes = bytes};
    const auto name = std::to_string(bytes);
    ExpectSound(Decode(Wav(kSound, format)), step, "wav " + name);
    ExpectSound(Decode(Wav(kSound, format, true)), step, "extensible wav " + name);
    ExpectSound(Decode(Aiff(kSound, format)), step, "aiff " + name);
    ExpectSound(Decode(Aiff(kSound, format, "NONE")), step, "aifc " + name);
    ExpectSound(Decode(Aiff(kSound, format, "sowt")), step, "sowt " + name);
  }
  for (const auto& [bytes, kind] : {std::pair{4u, "fl32"}, {8u, "fl64"}}) {
    const Format format{.bytes = bytes, .floats = true};
    ExpectSound(Decode(Wav(kSound, format)), 0.0f, "float wav");
    ExpectSound(Decode(Wav(kSound, format, true)), 0.0f, "extensible float wav");
    ExpectSound(Decode(Aiff(kSound, format, kind)), 0.0f, kind);
  }
}

// Of one sound, by FFmpeg 6.1.1, which knows nothing of testing.h.
TEST(FilesTest, FilesFromElsewhereAreRead) {
  const std::vector<float> right{0.5f, 0.25f, 0.0f, -0.25f, -0.5f, -0.75f, -1.0f, 0.625f};
  for (const std::string name :
       {"u8.wav", "s16.wav", "s24.wav", "f32.wav", "s24.aiff", "sowt.aif", "f32.aif"}) {
    std::ifstream in("domains/media/apps/magpie/testdata/ffmpeg_" + name, std::ios::binary);
    const Bytes file{std::istreambuf_iterator<char>(in), {}};
    const auto [samples, problem] = Decode(file);
    EXPECT_EQ(problem, "") << name;
    EXPECT_EQ(samples.rate, 44100.0f) << name;
    ASSERT_EQ(samples.left.size(), kSound.size()) << name;
    ASSERT_EQ(samples.right.size(), kSound.size()) << name;
    const float within = name == "u8.wav" ? 1.0f / 128.0f : 1.0f / 32768.0f;
    for (size_t i = 0; i < kSound.size(); ++i) {
      EXPECT_NEAR(samples.left[i], kSound[i], within) << name << i;
      EXPECT_NEAR(samples.right[i], right[i], within) << name << i;
    }
  }
}

TEST(FilesTest, AnAifcThatOnlySaysHowItsSamplesLieIsRead) {
  ExpectSound(Decode(Aiff(kSound, {}, "twos")), 1e-4f, "twos");
  ExpectSound(Decode(Aiff(kSound, {.bytes = 3}, "in24")), 1e-6f, "in24");
  ExpectSound(Decode(Aiff(kSound, {.bytes = 4}, "in32")), 1e-6f, "in32");
  ExpectSound(Decode(Aiff(kSound, {.bytes = 1}, "raw ")), 1.0f / 128.0f, "raw");
  ExpectSound(Decode(Aiff(kSound, {.bytes = 4, .floats = true}, "FL32")), 0.0f, "FL32");
  ExpectSound(Decode(Aiff(kSound, {.bytes = 8, .floats = true}, "FL64")), 0.0f, "FL64");
}

TEST(FilesTest, SamplesOfFewerBitsThanTheirBytesAreRead) {
  Bytes wav = Wav(kSound, {.bytes = 4}, true);
  wav[12 + 14 + 8 + 18] = 24;  // How many of the 32 count.
  ExpectSound(Decode(wav), 1e-6f, "24 in 32");
  Bytes aiff = Aiff(kSound);
  aiff[aiff.size() - 18 + 7] = 12;
  ExpectSound(Decode(aiff), 1e-3f, "12 in 16");
}

TEST(FilesTest, AnAiffsSoundCanStartLate) {
  Bytes file = Aiff(kSound);
  file[12 + 8 + 3] = 4;
  const auto [samples, problem] = Decode(file);
  EXPECT_EQ(problem, "");
  ASSERT_EQ(samples.left.size(), kSound.size() - 2);
  EXPECT_NEAR(samples.left[0], kSound[2], 1e-4f);
}

TEST(FilesTest, TheFirstTwoChannelsAreItsSides) {
  for (int channels : {2, 4}) {
    std::vector<float> turns;
    for (float sample : kSound)
      for (int c = 0; c < channels; ++c) turns.push_back(c == 0 ? sample : c == 1 ? 0.5f : 0.9f);
    for (const Bytes& file :
         {Wav(turns, {.channels = channels}), Aiff(turns, {.channels = channels})}) {
      const auto [samples, problem] = Decode(file);
      ASSERT_EQ(problem, "");
      ASSERT_EQ(samples.left.size(), kSound.size());
      ASSERT_EQ(samples.right.size(), kSound.size());
      for (size_t i = 0; i < kSound.size(); ++i) {
        EXPECT_NEAR(samples.left[i], kSound[i], 1e-4f);
        EXPECT_NEAR(samples.right[i], 0.5f, 1e-4f);
      }
    }
  }
}

TEST(FilesTest, TheRateIsTheFilesOwn) {
  for (int rate : {8000, 11025, 44100, 96000, 192000}) {
    EXPECT_EQ(Decode(Wav(kSound, {.rate = rate})).samples.rate, static_cast<float>(rate));
    EXPECT_EQ(Decode(Aiff(kSound, {.rate = rate})).samples.rate, static_cast<float>(rate));
  }
}

// As a recorder that lost its power leaves it, or one that never knew how long it would be.
TEST(FilesTest, OneCutShortPlaysAsFarAsItGoes) {
  Bytes file = Wav(kSound);
  file.resize(file.size() - 5);
  EXPECT_EQ(Decode(file).samples.left.size(), kSound.size() - 3);
  Bytes endless = Wav(kSound);
  const size_t size = endless.size() - 2 * kSound.size() - 4;
  for (size_t i = 0; i < 4; ++i) endless[size + i] = 0xff;
  EXPECT_EQ(Decode(endless).samples.left.size(), kSound.size());
  // Lengths that were to be written last.
  Bytes begun = endless;
  for (size_t i = 0; i < 4; ++i) begun[size + i] = begun[4 + i] = 0;
  EXPECT_EQ(Decode(begun).samples.left.size(), kSound.size());
}

TEST(FilesTest, WhatCannotBePlayedSaysWhy) {
  const auto problem = [](const Bytes& file) { return Decode(file).problem; };
  const std::string neither = "That isn't a WAV or AIFF file";
  EXPECT_EQ(problem({}), neither);
  EXPECT_EQ(problem(Bytes(1000, 'x')), neither);
  Bytes midi = Wav(kSound);
  midi[8] = 'M';
  EXPECT_EQ(problem(midi), neither);
  EXPECT_EQ(problem(Wav({})), "There is no sound in that file");
  EXPECT_EQ(problem(Aiff({})), "There is no sound in that file");
  EXPECT_EQ(problem(Aiff(kSound, {}, "ima4")), "That file is compressed, which Magpie can't read");
  Bytes law = Wav(kSound);
  law[12 + 14 + 8] = 7;  // Its format, after a chunk of 14.
  EXPECT_EQ(problem(law), "That file is compressed, which Magpie can't read");
  EXPECT_EQ(problem(Wav(kSound, {.rate = 3})), "That file is damaged");
  EXPECT_EQ(problem(Wav(std::vector<float>(8000 * kLongest + 1), {.rate = 8000})),
            "That is over a minute long");
  EXPECT_EQ(problem(Wav(std::vector<float>(8000 * kLongest), {.rate = 8000})), "");
  EXPECT_EQ(problem(Bytes(kLargestFile + 1)), "That file is over 32 MB");
}

// For the sanitizers to watch.
TEST(FilesTest, NoDamageIsTooMuch) {
  std::mt19937 random(1);
  for (const Bytes& whole : {Wav(kSound), Wav(kSound, {.channels = 2, .bytes = 3}, true),
                             Aiff(kSound), Aiff(kSound, {.bytes = 8, .floats = true}, "fl64")}) {
    for (size_t size = 0; size < whole.size(); ++size) Decode(std::span(whole).first(size));
    for (int i = 0; i < 20000; ++i) {
      Bytes file = whole;
      for (int changes = 1 + i % 4; changes > 0; --changes)
        file[random() % file.size()] = i % 3 == 0   ? 0xff
                                       : i % 3 == 1 ? 0
                                                    : static_cast<std::uint8_t>(random());
      const auto [samples, problem] = Decode(file);
      ASSERT_LE(samples.left.size(), file.size());
      ASSERT_TRUE(samples.right.empty() || samples.right.size() == samples.left.size());
      ASSERT_EQ(problem.empty(), !samples.left.empty());
    }
  }
}

}  // namespace
}  // namespace magpie
