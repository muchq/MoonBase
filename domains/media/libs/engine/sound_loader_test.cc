#include "domains/media/libs/engine/sound_loader.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <map>
#include <memory>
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

// Seconds at a far higher rate take a while, and an edit meanwhile can't wait for it.
TEST_F(SoundLoaderTest, EditsDoNotWaitForALongFile) {
  const auto slow = folder.getChildFile("Slow.wav");
  WriteSound(slow, Ramp(384000 * 9, 0.3f, 0.0f), 384000);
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

// A minute, whose pieces last a third of a second.
class LongSoundLoaderTest : public SoundLoaderTest {
 protected:
  static constexpr int kPiece = LongSound::kPiece;
  static constexpr Tick kSecond = 2 * kTicksPerBeat;
  LongSoundLoaderTest() {
    WriteSound(minute, Ramp(60 * 48000, 0.0f, 1e-7f));
    near.SetRate(48000);
    near.Load(-1, {{minute, 0, 60 * kSecond}});
    EXPECT_TRUE(Has(-1, 1));
    const std::scoped_lock lock(mutex);
    sound = sounds[-1][0].recording->pieces;
  }
  bool At(double second) const { return sound->Has(static_cast<int>(second * 48000) / kPiece); }
  int Count() const {
    int count = 0;
    for (int i = 0; i < sound->pieces(); ++i) count += sound->Has(i);
    return count;
  }
  [[nodiscard]] static bool Soon(const std::function<bool()>& so) {
    for (int i = 0; i < 2000 && !so(); ++i)
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    return so();
  }

  const juce::File minute = folder.getChildFile("Minute.wav");
  std::atomic<double> place = 0;
  int gaps = 0;  // Pieces that weren't there as the track got the sound that they are of.
  SoundLoader near{[this](int number, std::vector<PlacedSound> all) {
                     const std::scoped_lock lock(mutex);
                     std::vector<Ahead> next;
                     const TempoMap tempo;
                     AddAhead(all, tempo, tempo.SecondsAt(place), 0.4, next);
                     for (const auto& each : next) gaps += !each.sound->Has(each.piece);
                     sounds[number] = std::move(all);
                     changed.notify_all();
                   },
                   [this] { return place.load(); }};
  std::shared_ptr<LongSound> sound;
};

TEST_F(LongSoundLoaderTest, HasWhatIsNearThePlaceOfTheSong) {
  ASSERT_NE(sound, nullptr);
  EXPECT_TRUE(Soon([&] { return At(0) && At(3.9); }));
  for (const int second : {10, 20, 30}) {
    place = static_cast<double>(second * kSecond);
    EXPECT_TRUE(Soon([&] {
      return At(second - 2.9) && At(second) && At(second + 3.9) && !At(second - 4) &&
             !At(second + 5);
    })) << second;
  }
  // That and where it was told to start, which is the beginning.
  EXPECT_LE(Count(), (kAhead + kBehind + kAhead) * 48000 / kPiece + 4);
}

TEST_F(LongSoundLoaderTest, HasWhereItWillPlayFromBeforeItDoes) {
  near.Prepare(40.0 * kSecond, std::chrono::seconds(20));
  EXPECT_TRUE(At(40) && At(40.4));
  EXPECT_TRUE(Soon([&] { return At(43.9) && At(0); }));  // It still plays at the start.
}

TEST_F(LongSoundLoaderTest, DoesNotWaitForWhatItCannotHave) {
  const auto begins = std::chrono::steady_clock::now();
  near.Prepare(100.0 * kSecond);  // After all there is.
  near.Load(-2, {{folder.getChildFile("None.wav"), 0, kSecond}});
  near.Prepare(0);
  EXPECT_LT(std::chrono::steady_clock::now() - begins, std::chrono::milliseconds(400));
}

TEST_F(LongSoundLoaderTest, HasBothEndsOfTheLoop) {
  near.SetTimeline({.loop = Loop{20 * kSecond, 30 * kSecond}});
  place = 25.0 * kSecond;
  EXPECT_TRUE(Soon([&] { return At(20) && At(23.9) && At(27.1) && At(29.9) && !At(45); }));
  near.SetTimeline({});
  place = 50.0 * kSecond;
  EXPECT_TRUE(Soon([&] { return !At(20) && !At(29.9) && At(50); }));
}

// As the song may be playing there.
TEST_F(LongSoundLoaderTest, WhatAnEditBringsHasWhatItBeginsWithAtOnce) {
  place = 30.0 * kSecond;
  ASSERT_TRUE(Soon([&] { return At(30) && At(33.9) && !At(20); }));
  near.Load(-1, {{minute, 20 * kSecond, 30 * kSecond, 30.0}});  // Which is 40 seconds into it.
  const auto other = folder.getChildFile("Other.wav");          // And one that it has yet to open.
  ASSERT_TRUE(minute.copyFileTo(other));
  near.Load(-2, {{other, 0, 60 * kSecond}});
  ASSERT_TRUE(Has(-2, 1));
  const std::scoped_lock lock(mutex);
  EXPECT_EQ(gaps, 0);
}

// The song goes round and jumps while pieces come and go. The sanitizers watch.
TEST_F(LongSoundLoaderTest, PlaysWhileItReads) {
  constexpr int kBlock = 4800;
  near.SetTimeline({.loop = Loop{2 * kSecond, 12 * kSecond}});
  const TimedSounds timed(sounds[-1], TempoMap());
  SoundPlayer player;
  std::array<std::array<float, kBlock>, 2> audio{};
  const std::array to{audio[0].data(), audio[1].data()};
  const auto play = [&](std::int64_t at) {
    for (auto& side : audio) side.fill(0.0f);
    place = static_cast<double>(at) / 48000 * kSecond;
    return player.Play(timed, 1, at, {0.0, 48000}, true, to.data(), kBlock);
  };
  int lacked = 0;
  for (const int from : {0, 40, 20}) {
    near.Prepare(static_cast<double>(from * kSecond), std::chrono::seconds(20));
    for (std::int64_t at = from * 48000; at < (from + 15) * 48000; at += kBlock) {
      lacked += !play(at);
      std::this_thread::sleep_for(std::chrono::milliseconds(5));  // 20 times as fast.
    }
  }
  EXPECT_EQ(lacked, 0);
}

TEST_F(LongSoundLoaderTest, FollowsTheTempo) {
  near.SetTimeline({.tempo = {{0, 60}}});
  place = 10.0 * kSecond;
  EXPECT_TRUE(Soon([&] { return At(20) && !At(10); }));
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
