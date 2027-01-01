#include "domains/media/apps/studio/waves.h"

#include <gtest/gtest.h>

#include <chrono>
#include <thread>

#include "domains/media/libs/engine/sound_file.h"
#include "domains/media/libs/engine/testing/wav.h"

namespace studio {
namespace {

using engine::testing::Ramp;
using engine::testing::WriteSound;

class WavesTest : public ::testing::Test {
 protected:
  WavesTest() {
    folder.deleteRecursively();
    folder.createDirectory();
  }
  ~WavesTest() override { folder.deleteRecursively(); }

  static bool Never() { return false; }
  Peaks Read() {
    juce::String error;
    const auto reader = engine::OpenSound(file, error);
    EXPECT_NE(reader, nullptr) << error;
    return {*reader, Never};
  }
  // Until it has read `of`, or can't.
  const Peaks* Wait(Waves& waves, const juce::File& of) {
    for (int i = 0; i < 1000 && waves.Of(of) == nullptr; ++i)
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    return waves.Of(of);
  }

  const juce::File folder = juce::File(::testing::TempDir()).getChildFile("waves_test");
  const juce::File file = folder.getChildFile("One.wav");
};

TEST_F(WavesTest, SayHowFarASoundGoesEitherWay) {
  auto audio = Ramp(48000, 0.0f, 0.0f);
  for (int i = 24000; i < 36000; ++i) {
    audio.setSample(0, i, 0.5f);
    audio.setSample(1, i, -0.25f);  // Of either channel.
  }
  WriteSound(file, audio);
  const auto peaks = Read();
  EXPECT_EQ(peaks.Between(0.0, 0.4), (Peaks::Range{0.0f, 0.0f}));
  EXPECT_EQ(peaks.Between(0.55, 0.56), (Peaks::Range{-0.25f, 0.5f}));
  EXPECT_EQ(peaks.Between(0.0, 1.0), (Peaks::Range{-0.25f, 0.5f}));
  EXPECT_EQ(peaks.Between(0.8, 1.0), (Peaks::Range{0.0f, 0.0f}));
  // Past either end there is nothing.
  EXPECT_EQ(peaks.Between(-2.0, -1.0), (Peaks::Range{0.0f, 0.0f}));
  EXPECT_EQ(peaks.Between(1.5, 2.0), (Peaks::Range{0.0f, 0.0f}));
}

// However long what is drawn as one line is, and wherever in it the click.
TEST_F(WavesTest, MissNoClick) {
  for (const int at : {0, 255, 256, 4095, 65536, 299999}) {
    auto audio = Ramp(300000, 0.0f, 0.0f, 1);
    audio.setSample(0, at, 1.0f);
    WriteSound(file, audio);
    const auto peaks = Read();
    const double there = at / 48000.0;
    for (const double wide : {1e-5, 0.01, 0.1, 1.0, 6.0})
      EXPECT_EQ(peaks.Between(there - wide / 2, there + wide / 2).high, 1.0f) << at << ' ' << wide;
  }
}

TEST_F(WavesTest, AreReadOnAThreadOfTheirOwn) {
  WriteSound(file, Ramp(48000, 0.5f, 0.0f));
  Waves waves;
  EXPECT_EQ(waves.Of(file), nullptr);
  const auto* const peaks = Wait(waves, file);
  ASSERT_NE(peaks, nullptr);
  EXPECT_EQ(peaks->Between(0.0, 1.0).high, 0.5f);
  EXPECT_TRUE(waves.Tick());
  EXPECT_FALSE(waves.Tick());
}

TEST_F(WavesTest, OneThatCannotBeReadIsTriedAgainOnceAsked) {
  Waves waves;
  const auto other = folder.getChildFile("Other.wav");
  WriteSound(other, Ramp(100, 0.5f, 0.0f));
  EXPECT_EQ(waves.Of(file), nullptr);
  ASSERT_NE(Wait(waves, other), nullptr);  // Which comes after it.
  WriteSound(file, Ramp(100, 0.5f, 0.0f));
  waves.Keep({file, other});
  EXPECT_NE(Wait(waves, file), nullptr);
}

TEST_F(WavesTest, ForgetsWhatIsNoLongerThere) {
  WriteSound(file, Ramp(100, 0.5f, 0.0f));
  Waves waves;
  ASSERT_NE(Wait(waves, file), nullptr);
  ASSERT_TRUE(waves.Tick());
  waves.Keep({});
  EXPECT_EQ(waves.Of(file), nullptr);  // Until it is read again.
  EXPECT_NE(Wait(waves, file), nullptr);
}

TEST_F(WavesTest, ALongOneDoesNotHoldUpTheEnd) {
  WriteSound(file, Ramp(40000000, 0.5f, 0.0f, 1), 48000, std::make_unique<juce::WavAudioFormat>(),
             8);
  const auto start = std::chrono::steady_clock::now();
  {
    Waves waves;
    waves.Of(file);
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  EXPECT_LT(std::chrono::steady_clock::now() - start, std::chrono::milliseconds(100));
}

}  // namespace
}  // namespace studio
