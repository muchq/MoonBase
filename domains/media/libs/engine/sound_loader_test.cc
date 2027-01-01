#include "domains/media/libs/engine/sound_loader.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <map>
#include <mutex>
#include <thread>
#include <vector>

#include "domains/media/libs/engine/testing/wav.h"

namespace engine {
namespace {

using testing::Ramp;
using testing::WriteSound;

class SoundLoaderTest : public ::testing::Test {
 protected:
  SoundLoaderTest() {
    folder.createDirectory();
    WriteSound(one, Ramp(100, 0.1f, 0.0f));
    WriteSound(two, Ramp(200, 0.2f, 0.0f), 44100);
  }
  ~SoundLoaderTest() override { folder.deleteRecursively(); }

  using Sounds = std::map<int, std::vector<PlacedSound>>;
  // Until what the tracks have is so.
  [[nodiscard]] bool Until(const std::function<bool(const Sounds&)>& so) {
    std::unique_lock lock(mutex);
    return changed.wait_for(lock, std::chrono::seconds(20), [&] { return so(sounds); });
  }
  [[nodiscard]] bool Has(int number, size_t count, double rate = 48000) {
    return Until([&](const Sounds& all) {
      const auto found = all.find(number);
      return found != all.end() && found->second.size() == count &&
             std::ranges::all_of(found->second,
                                 [&](const auto& each) { return each.recording->rate == rate; });
    });
  }

  const juce::File folder = juce::File(::testing::TempDir()).getChildFile("loader");
  const juce::File one = folder.getChildFile("One.wav"), two = folder.getChildFile("Two.wav");
  std::mutex mutex;
  std::condition_variable changed;
  Sounds sounds;
  std::vector<size_t> counts;  // Of each time that it was set.
  SoundLoader loader{[this](int number, std::vector<PlacedSound> all) {
    const std::scoped_lock lock(mutex);
    counts.push_back(all.size());
    sounds[number] = std::move(all);
    changed.notify_all();
  }};
};

TEST_F(SoundLoaderTest, ATrackHasWhatIsInItsFiles) {
  loader.SetRate(48000);
  loader.Load(-1, {{one, 5, 6, 0.5}, {two, 7, 8}});
  ASSERT_TRUE(Has(-1, 2));
  EXPECT_EQ(counts, (std::vector<size_t>{0, 1, 2}));  // Each as soon as it can be.
  const auto& first = sounds[-1][0];
  EXPECT_EQ(first.at, 5);
  EXPECT_EQ(first.length, 6);
  EXPECT_EQ(first.from, 0.5);
  EXPECT_EQ(first.recording->audio.getSample(0, 99), 0.1f);
  EXPECT_EQ(sounds[-1][1].recording->audio.getNumSamples(), 218);
}

TEST_F(SoundLoaderTest, ReadsAFileOnce) {
  loader.SetRate(48000);
  loader.Load(-1, {{one, 0, 1}, {one, 1, 1}});
  loader.Load(-2, {{one, 2, 1}});
  ASSERT_TRUE(Has(-1, 2));
  ASSERT_TRUE(Has(-2, 1));
  EXPECT_EQ(sounds[-1][0].recording, sounds[-1][1].recording);
  EXPECT_EQ(sounds[-1][0].recording, sounds[-2][0].recording);
}

TEST_F(SoundLoaderTest, WhatIsGoneIsGoneAtOnce) {
  loader.SetRate(48000);
  loader.Load(-1, {{one, 0, 1}});
  ASSERT_TRUE(Has(-1, 1));
  const std::weak_ptr recording = sounds[-1][0].recording;
  loader.Load(-1, {});
  EXPECT_TRUE(Has(-1, 0));
  EXPECT_TRUE(Until([&](const Sounds&) { return recording.expired(); }));
}

// A minute at another rate takes a while, and an edit meanwhile can't wait for it.
TEST_F(SoundLoaderTest, EditsDoNotWaitForALongFile) {
  const auto slow = folder.getChildFile("Slow.wav");
  WriteSound(slow, Ramp(44100 * 60, 0.3f, 0.0f), 44100);
  loader.SetRate(48000);
  loader.Load(-1, {{one, 0, 1}});
  ASSERT_TRUE(Has(-1, 1));
  loader.Load(-2, {{slow, 0, 1}});
  std::this_thread::sleep_for(std::chrono::milliseconds(20));  // It has begun.
  loader.Load(-1, {});
  EXPECT_TRUE(Until([&](const Sounds& all) { return all.at(-1).empty(); }));
  {
    const std::scoped_lock lock(mutex);
    EXPECT_TRUE(!sounds.contains(-2) || sounds[-2].empty());
  }
  EXPECT_TRUE(Has(-2, 1));
}

TEST_F(SoundLoaderTest, WhatCannotBeReadStopsNothingElse) {
  loader.SetRate(48000);
  loader.Load(-1, {{folder.getChildFile("None.wav"), 0, 1}, {one, 0, 1}});
  EXPECT_TRUE(Has(-1, 1));
}

TEST_F(SoundLoaderTest, OneThatIsBackIsReadAfterTheNextEdit) {
  const auto late = folder.getChildFile("Late.wav");
  loader.SetRate(48000);
  loader.Load(-1, {{late, 0, 1}, {one, 0, 1}});
  ASSERT_TRUE(Has(-1, 1));
  WriteSound(late, Ramp(100, 0.3f, 0.0f));
  loader.Load(-1, {{late, 0, 1}, {one, 1, 1}});
  EXPECT_TRUE(Has(-1, 2));
}

TEST_F(SoundLoaderTest, AnotherRateReadsThemAgain) {
  loader.SetRate(48000);
  loader.Load(-1, {{one, 0, 1}});
  ASSERT_TRUE(Has(-1, 1));
  loader.SetRate(96000);
  EXPECT_TRUE(Has(-1, 1, 96000));
}

TEST_F(SoundLoaderTest, ReadsNothingBeforeItKnowsTheRate) {
  loader.Load(-1, {{one, 0, 1}});
  std::this_thread::sleep_for(std::chrono::milliseconds(50));
  EXPECT_TRUE(Until([&](const Sounds&) { return counts == std::vector<size_t>{0}; }));
  loader.SetRate(44100);
  ASSERT_TRUE(Has(-1, 1, 44100));
}

}  // namespace
}  // namespace engine
