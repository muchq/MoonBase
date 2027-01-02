#include "domains/media/libs/engine/sound_file.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <numbers>
#include <string_view>
#include <utility>

#include "domains/media/libs/engine/testing/wav.h"

namespace engine {
namespace {

using testing::Ramp;
using testing::WriteSound;

juce::AudioBuffer<float> Sine(double hertz, int rate, int samples) {
  juce::AudioBuffer<float> audio(1, samples);
  for (int i = 0; i < samples; ++i)
    audio.setSample(0, i, static_cast<float>(std::sin(2 * std::numbers::pi * hertz * i / rate)));
  return audio;
}

class SoundFileTest : public ::testing::Test {
 protected:
  SoundFileTest() { folder.createDirectory(); }
  ~SoundFileTest() override { folder.deleteRecursively(); }

  std::shared_ptr<const Recording> Read(double rate = 48000) {
    return ReadRecording(file, rate, error);
  }

  const juce::File folder = juce::File(::testing::TempDir()).getChildFile("sound_file");
  const juce::File file = folder.getChildFile("One.wav");
  juce::String error;
};

TEST_F(SoundFileTest, HasTheSamplesOfItsFile) {
  const auto audio = Ramp(1000, 0.0f, 0.0009f);
  WriteSound(file, audio);
  const auto read = Read();
  ASSERT_NE(read, nullptr) << error;
  EXPECT_EQ(read->rate, 48000);
  ASSERT_EQ(read->audio.getNumChannels(), 2);
  ASSERT_EQ(read->audio.getNumSamples(), 1000);
  for (int c = 0; c < 2; ++c)
    for (int i = 0; i < 1000; ++i) ASSERT_EQ(read->audio.getSample(c, i), audio.getSample(c, i));
}

TEST_F(SoundFileTest, ReadsAiffWhateverItIsCalled) {
  const auto audio = Ramp(100, 0.0f, 0.009f, 1);
  WriteSound(file, audio, 48000, std::make_unique<juce::AiffAudioFormat>(), 24);
  const auto read = Read();
  ASSERT_NE(read, nullptr) << error;
  ASSERT_EQ(read->audio.getNumChannels(), 1);
  ASSERT_EQ(read->audio.getNumSamples(), 100);
  for (int i = 0; i < 100; ++i)
    ASSERT_NEAR(read->audio.getSample(0, i), audio.getSample(0, i), 1e-6f);
}

TEST_F(SoundFileTest, HasTheFirstTwoOfManyChannels) {
  WriteSound(file, Ramp(100, 0.5f, 0.0f, 6));
  const auto read = Read();
  ASSERT_NE(read, nullptr) << error;
  ASSERT_EQ(read->audio.getNumChannels(), 2);
  EXPECT_EQ(read->audio.getSample(0, 99), 0.5f);
  EXPECT_EQ(read->audio.getSample(1, 99), -0.5f);
}

TEST_F(SoundFileTest, SaysWhenItWasLastLoud) {
  auto audio = Ramp(20000, 0.01f, 0.0f);
  audio.setSample(1, 9999, -0.5f);  // On one side.
  WriteSound(file, audio, 10000);
  const auto sound = OpenSound(file, error);
  ASSERT_NE(sound, nullptr) << error;
  EXPECT_EQ(LoudUntil(*sound, 0.0, 0.1f), 1.0);
  EXPECT_EQ(LoudUntil(*sound, 0.5, 0.1f), 1.0);
  EXPECT_EQ(LoudUntil(*sound, 1.5, 0.1f), 1.5);
  EXPECT_EQ(LoudUntil(*sound, 0.0, 0.001f), 2.0);
  EXPECT_EQ(LoudUntil(*sound, 3.0, 0.001f), 3.0);
}

TEST_F(SoundFileTest, SaysWhatItCannotRead) {
  EXPECT_EQ(Read(), nullptr);
  EXPECT_EQ(error, "Can't read One.wav");
  file.replaceWithText("Not a sound");
  error.clear();
  EXPECT_EQ(Read(), nullptr);
  EXPECT_EQ(error, "One.wav isn't a WAV or AIFF file");
}

// A header can say anything, and what it says is what gets allocated.
TEST_F(SoundFileTest, TakesNoneThatIsLongerThanADay) {
  testing::WriteLong(file, 24 * 60 * 60 + 1, 2000);
  EXPECT_EQ(Read(), nullptr);
  EXPECT_EQ(error, "One.wav is longer than a day");
}

// It takes as little time as it does room.
TEST_F(SoundFileTest, TakesOneOfADay) {
  testing::WriteLong(file, 24 * 60 * 60, 44100);
  const auto recording = ReadRecording(file, 48000, error);
  ASSERT_NE(recording, nullptr) << error;
  EXPECT_EQ(recording->samples(), std::int64_t{24 * 60 * 60} * 48000);
  auto& sound = *recording->pieces;
  ASSERT_TRUE(sound.Read(sound.pieces() / 2));
  EXPECT_NEAR(sound.Get(sound.pieces() / 2)->getSample(0, 100), -1.0f, 1e-3f);
}

// As a recorder that was cut off leaves it, or a program that writes as it goes.
TEST_F(SoundFileTest, SaysThatOneWithoutItsEndCannotBeRead) {
  WriteSound(file, Ramp(1000, 0.5f, 0.0f));
  juce::MemoryBlock bytes;
  ASSERT_TRUE(file.loadFileAsData(bytes));
  ASSERT_TRUE(file.replaceWithData(bytes.getData(), bytes.getSize() - 100));
  EXPECT_EQ(Read(), nullptr);
  EXPECT_EQ(error, "Can't read One.wav");
}

// Either could ask for far more memory than the file takes.
TEST_F(SoundFileTest, TakesNoRateThatNoSoundHas) {
  for (const int rate : {1999, 384001}) {
    SCOPED_TRACE(rate);
    WriteSound(file, Ramp(100, 0.5f, 0.0f), rate);
    EXPECT_EQ(Read(), nullptr);
    EXPECT_EQ(error, "Can't read One.wav");
  }
  for (const int rate : {2000, 384000}) {
    WriteSound(file, Ramp(100, 0.5f, 0.0f), rate);
    EXPECT_NE(Read(), nullptr) << rate;
  }
}

TEST_F(SoundFileTest, TakesNoLengthThatCannotBe) {
  WriteSound(file, Ramp(1000, 0.5f, 0.0f), 48000, std::make_unique<juce::AiffAudioFormat>(), 24);
  juce::MemoryBlock bytes;
  ASSERT_TRUE(file.loadFileAsData(bytes));
  auto* const data = static_cast<char*>(bytes.getData());
  const std::string_view all(data, bytes.getSize());
  const auto common = all.find("COMM");
  ASSERT_NE(common, std::string_view::npos);
  std::fill_n(data + common + 10, 4, '\xff');  // How many samples it says there are.
  ASSERT_TRUE(file.replaceWithData(data, bytes.getSize()));
  EXPECT_EQ(Read(), nullptr);
  EXPECT_EQ(error, "Can't read One.wav");
}

TEST_F(SoundFileTest, WhatIsNoNumberIsSilent) {
  auto audio = Ramp(3, 0.5f, 0.0f, 1);
  audio.setSample(0, 0, std::numeric_limits<float>::quiet_NaN());
  audio.setSample(0, 1, std::numeric_limits<float>::infinity());
  WriteSound(file, audio);
  const auto read = Read();
  ASSERT_NE(read, nullptr) << error;
  EXPECT_EQ(read->audio.getSample(0, 0), 0.0f);
  EXPECT_EQ(read->audio.getSample(0, 1), 0.0f);
  EXPECT_EQ(read->audio.getSample(0, 2), 0.5f);
}

TEST_F(SoundFileTest, LastsAsLongAtAnotherRate) {
  WriteSound(file, Ramp(44100, 0.25f, 0.0f), 44100);
  const auto read = Read();
  ASSERT_NE(read, nullptr) << error;
  EXPECT_EQ(read->rate, 48000);
  ASSERT_EQ(read->audio.getNumSamples(), 48000);
  for (int c = 0; c < 2; ++c)
    for (int i = 200; i < 47800; ++i)
      ASSERT_NEAR(read->audio.getSample(c, i), c == 0 ? 0.25f : -0.25f, 1e-5f) << i;
}

// To what 16 bits can hold.
TEST(ResampleTest, ASineStaysThatSineToTheSample) {
  for (const auto& [from, to] : {std::pair{44100, 48000},
                                 {48000, 44100},
                                 {96000, 48000},
                                 {48000, 96000},
                                 {44100, 88200},
                                 {192000, 44100}})
    for (const double hertz : {30.0, 1000.0, 10000.0, 19500.0}) {
      SCOPED_TRACE(::testing::Message() << hertz << " Hz, " << from << " to " << to);
      const auto audio = Resample(Sine(hertz, from, from / 4), from, to);
      const auto wanted = Sine(hertz, to, to / 4);
      ASSERT_EQ(audio.getNumSamples(), wanted.getNumSamples());
      float most = 0.0f;
      for (int i = 1000; i < wanted.getNumSamples() - 1000; ++i)
        most = std::max(most, std::abs(audio.getSample(0, i) - wanted.getSample(0, i)));
      EXPECT_LT(most, 3e-5f);
    }
}

TEST(ResampleTest, NothingFoldsBackFromAboveWhatItCanHold) {
  const auto audio = Resample(Sine(30000, 96000, 24000), 96000, 44100);
  ASSERT_EQ(audio.getNumSamples(), 11025);
  EXPECT_LT(audio.getMagnitude(1000, 9000), 3e-5f);
}

}  // namespace
}  // namespace engine
