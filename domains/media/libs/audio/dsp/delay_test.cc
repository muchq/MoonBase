#include "domains/media/libs/audio/dsp/delay.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
#include <numbers>
#include <random>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "domains/media/libs/audio/testing/signal.h"

namespace audio {
namespace {

using Sound = std::vector<float>;
using testing::LargestStep;
using testing::Peak;
using testing::Tone;

constexpr float kRate = 48000.0f;
constexpr size_t kSecond = 48000;

float Db(float gain) { return 20.0f * std::log10(gain); }

Sound Sine(size_t samples, float hz, float level) {
  Sound sound(samples);
  for (size_t i = 0; i < samples; ++i)
    sound[i] = level * static_cast<float>(
                           std::sin(2.0 * std::numbers::pi * hz * static_cast<double>(i) / kRate));
  return sound;
}
Sound Click(size_t samples, float level = 1.0f) {
  Sound sound(samples);
  sound[0] = level;
  return sound;
}
Sound Noise(size_t samples, float level) {
  std::mt19937 random(1);
  std::uniform_real_distribution<float> any(-level, level);
  Sound sound(samples);
  for (float& s : sound) s = any(random);
  return sound;
}
Sound Part(const Sound& sound, size_t from, size_t samples) {
  const auto start = sound.begin() + static_cast<std::ptrdiff_t>(from);
  return {start, start + static_cast<std::ptrdiff_t>(samples)};
}

void Play(Delay& delay, const DelaySettings& settings, Sound& left, Sound* right = nullptr) {
  delay.Process(settings, left.data(), right == nullptr ? nullptr : right->data(),
                static_cast<int>(left.size()));
}
Delay Ready(float rate = kRate) {
  Delay delay;
  delay.Prepare(rate);
  return delay;
}
Sound Delayed(Sound sound, const DelaySettings& settings, float rate = kRate) {
  Delay delay = Ready(rate);
  Play(delay, settings, sound);
  return sound;
}

TEST(DelayTest, EachRepeatLandsOnItsSampleAndIsQuieterByTheFeedback) {
  for (float rate : {44100.0f, 48000.0f, 96000.0f})
    for (float time : {0.001f, 0.0123f, 0.3333f, 0.5f}) {
      const auto apart = static_cast<size_t>(std::lround(time * rate));
      const Sound out =
          Delayed(Click(4 * apart + 1), {.time_s = time, .feedback = 0.5f, .mix = 1.0f}, rate);
      Sound expected(out.size());
      for (size_t k = 1; k <= 4; ++k)
        expected[k * apart] = std::pow(0.5f, static_cast<float>(k - 1));
      EXPECT_EQ(out, expected) << time << " at " << rate;
    }
}

TEST(DelayTest, TheLongestIsFourSecondsAtAnyRate) {
  for (float rate : {44100.0f, 192000.0f})
    for (float time : {4.0f, 9.0f}) {
      const auto apart = static_cast<size_t>(4.0f * rate);
      const Sound out = Delayed(Click(apart + 1), {.time_s = time, .mix = 1.0f}, rate);
      EXPECT_EQ(out[apart], 1.0f);
      EXPECT_EQ(Peak(Part(out, 0, apart)), 0.0f);
    }
}

const NoteLength& Note(const std::string& name) {
  return *std::ranges::find_if(kNoteLengths, [&](const auto& note) { return note.name == name; });
}

TEST(DelayTest, ANoteLastsAsLongAsTheSongsTempoSays) {
  const auto seconds = [](const char* note, double bpm, double bar = 4.0) {
    return Delay::SecondsOf(Note(note), {.bpm = bpm, .bar = bar, .position = {}});
  };
  EXPECT_FLOAT_EQ(seconds("1/4", 120.0), 0.5f);
  EXPECT_FLOAT_EQ(seconds("1/8 dotted", 120.0), 0.375f);
  EXPECT_FLOAT_EQ(seconds("1/16 triplet", 90.0), 60.0f / 90.0f / 6.0f);
  EXPECT_FLOAT_EQ(seconds("1 bar", 120.0), 2.0f);
  EXPECT_FLOAT_EQ(seconds("1 bar", 120.0, 3.0), 1.5f);
}

// So that it still lands on the beat.
TEST(DelayTest, ANoteThatIsTooLongIsHalvedUntilItFits) {
  const auto bar = [](double bpm) {
    return Delay::SecondsOf(Note("1 bar"), {.bpm = bpm, .bar = 4.0, .position = {}});
  };
  EXPECT_FLOAT_EQ(bar(60.0), 4.0f);
  EXPECT_FLOAT_EQ(bar(50.0), 2.4f);
  EXPECT_FLOAT_EQ(bar(10.0), 3.0f);
}

TEST(DelayTest, FullFeedbackHoldsASoundAsItIs) {
  const Sound out =
      Delayed(Click(200 * 480 + 1, 0.7f), {.time_s = 0.01f, .feedback = 1.0f, .mix = 1.0f});
  for (size_t k = 1; k <= 200; ++k) ASSERT_FLOAT_EQ(out[k * 480], 0.7f) << k;
}

TEST(DelayTest, FullFeedbackHoldsASoundHoweverItGotThere) {
  Delay delay = Ready(192000.0f);
  Sound silence(192000), sound = Click(20 * 192000 + 1);
  Play(delay, {.time_s = 0.001f, .feedback = 0.4f, .mix = 1.0f}, silence);
  const DelaySettings full{.time_s = 0.001f, .feedback = 1.0f, .mix = 1.0f};
  silence.assign(192000, 0.0f);
  Play(delay, full, silence);
  Play(delay, full, sound);
  EXPECT_NEAR(sound.back(), 1.0f, 0.01f);
}

TEST(DelayTest, FullFeedbackNeverRunsAway) {
  for (bool ping_pong : {false, true}) {
    Delay delay = Ready();
    // A cycle of this fits the time exactly, so every repeat adds to the last.
    Sound left = Sine(20 * kSecond, 100.0f, 1.0f), right = left;
    Play(delay, {.time_s = 0.1f, .feedback = 1.0f, .ping_pong = ping_pong, .mix = 1.0f}, left,
         &right);
    for (const Sound& side : {left, right}) {
      EXPECT_LE(Peak(side), 2.0f);
      EXPECT_GT(Peak(Part(side, 19 * kSecond, kSecond)), 1.0f) << "It is full by now";
    }
  }
}

TEST(DelayTest, EachRepeatLosesMoreToTheCuts) {
  const auto levels = [](float hz, DelaySettings settings) {
    settings.time_s = 0.5f;
    settings.feedback = 1.0f;
    settings.mix = 1.0f;
    Sound sound = Sine(kSecond / 4, hz, 0.5f);
    sound.resize(2 * kSecond);
    const Sound out = Delayed(sound, settings);
    std::vector<float> db;
    for (size_t k = 1; k <= 3; ++k)
      db.push_back(Db(Tone(Part(out, k * kSecond / 2 + 4800, 4800), hz, kRate) / 0.5f));
    return db;
  };
  // Half the power is left at a cut, and a twelfth of the level an octave and more beyond it.
  for (const auto& [hz, settings, first] :
       {std::tuple(300.0f, DelaySettings{.low_cut_hz = 300.0f}, -3.0f),
        {3000.0f, DelaySettings{.high_cut_hz = 3000.0f}, -3.0f},
        {100.0f, DelaySettings{.low_cut_hz = 200.0f}, -12.3f},
        {2000.0f, DelaySettings{.high_cut_hz = 1000.0f}, -12.5f},
        {3000.0f, DelaySettings{.low_cut_hz = 200.0f}, 0.0f},
        {200.0f, DelaySettings{.high_cut_hz = 3000.0f}, 0.0f}}) {
    const auto db = levels(hz, settings);
    for (size_t k = 0; k < 3; ++k)
      EXPECT_NEAR(db[k], static_cast<float>(k + 1) * first, 0.4f * static_cast<float>(k + 1))
          << hz << " Hz, repeat " << k + 1;
  }
}

TEST(DelayTest, TheSidesStayApart) {
  Delay delay = Ready();
  Sound left = Click(2000), right(2000);
  Play(delay, {.time_s = 0.01f, .feedback = 0.5f, .mix = 1.0f}, left, &right);
  EXPECT_EQ(left[480], 1.0f);
  EXPECT_EQ(Peak(right), 0.0f);
}

TEST(DelayTest, PingPongGoesLeftThenRightWhereverTheSoundIs) {
  const DelaySettings settings{.time_s = 0.01f, .feedback = 0.5f, .ping_pong = true, .mix = 1.0f};
  for (const auto& [l, r] : {std::pair(1.0f, 1.0f), {1.0f, 0.0f}, {0.0f, 1.0f}}) {
    Delay delay = Ready();
    Sound left = Click(4 * 480 + 1, l), right = Click(4 * 480 + 1, r);
    Play(delay, settings, left, &right);
    const float first = (l + r) / 2.0f;
    Sound expected_left(left.size()), expected_right(left.size());
    expected_left[480] = first;
    expected_right[960] = first / 2.0f;
    expected_left[1440] = first / 4.0f;
    expected_right[1920] = first / 8.0f;
    EXPECT_EQ(left, expected_left);
    EXPECT_EQ(right, expected_right);
  }
}

TEST(DelayTest, PingPongLosesNoRepeatsInMono) {
  const DelaySettings plain{.time_s = 0.01f, .feedback = 0.5f, .mix = 1.0f};
  auto crossed = plain;
  crossed.ping_pong = true;
  EXPECT_EQ(Delayed(Click(2000), crossed), Delayed(Click(2000), plain));
}

TEST(DelayTest, MixGoesFromWhatCameInToOnlyTheRepeats) {
  const auto at = [](float mix) {
    const Sound out = Delayed(Click(481), {.time_s = 0.01f, .mix = mix});
    return std::pair(out[0], out[480]);
  };
  EXPECT_EQ(at(0.0f), std::pair(1.0f, 0.0f));
  EXPECT_EQ(at(0.25f), std::pair(0.75f, 0.25f));
  EXPECT_EQ(at(1.0f), std::pair(0.0f, 1.0f));
}

// A tone that has filled the line, then a change of time. Returns what comes after it.
Sound Changed(float from, float to, float hz, size_t samples) {
  Delay delay = Ready();
  Sound tone = Sine(5 * kSecond + samples, hz, 0.5f);
  delay.Process({.time_s = from, .feedback = 0.0f, .mix = 1.0f}, tone.data(), nullptr, 5 * kSecond);
  delay.Process({.time_s = to, .feedback = 0.0f, .mix = 1.0f}, tone.data() + 5 * kSecond, nullptr,
                static_cast<int>(samples));
  return Part(tone, 5 * kSecond, samples);
}

TEST(DelayTest, ALongSlideIsAnOctaveUpWhenShorterAndDownWhenLonger) {
  EXPECT_NEAR(Tone(Changed(3.0f, 0.5f, 500.0f, kSecond), 1000.0f, kRate), 0.5f, 0.02f);
  EXPECT_NEAR(Tone(Changed(0.5f, 3.0f, 500.0f, kSecond), 250.0f, kRate), 0.5f, 0.02f);
}

TEST(DelayTest, ASlideNeverClicks) {
  constexpr float kHz = 200.0f;
  const float step = LargestStep(Sine(kSecond, kHz, 0.5f));
  for (const auto& [from, to] :
       {std::pair(3.0f, 0.5f), {0.5f, 3.0f}, {0.5f, 0.501f}, {0.375f, 0.36f}, {0.001f, 4.0f}})
    // An octave up is twice as steep.
    EXPECT_LE(LargestStep(Changed(from, to, kHz, 9 * kSecond)), 2.05f * step) << from << to;
}

TEST(DelayTest, ASlideNeverClicksWithSoundOnOneSide) {
  const Sound tone = Sine(2 * kSecond, 200.0f, 0.5f);
  for (size_t side : {0u, 1u}) {
    Delay delay = Ready();
    std::array<Sound, 2> sides{Sound(2 * kSecond), Sound(2 * kSecond)};
    sides[side] = tone;
    const auto play = [&](float time, size_t from) {
      delay.Process({.time_s = time, .feedback = 0.0f, .mix = 1.0f}, sides[0].data() + from,
                    sides[1].data() + from, kSecond);
    };
    play(0.5f, 0);
    play(0.3012f, kSecond);
    EXPECT_LE(LargestStep(Part(sides[side], kSecond - 1, kSecond)), 2.05f * LargestStep(tone))
        << side;
  }
}

TEST(DelayTest, ASlideEndsOnTheSample) {
  for (const auto& [from, to] : {std::pair(0.5f, 0.3f), {0.3f, 0.5f}, {0.3f, 0.30001f}}) {
    Delay delay = Ready();
    Sound noise = Noise(2 * kSecond, 0.1f);
    Play(delay, {.time_s = from, .feedback = 0.0f, .mix = 1.0f}, noise);
    noise = Noise(2 * kSecond, 0.1f);
    const DelaySettings settings{.time_s = to, .feedback = 0.0f, .mix = 1.0f};
    Play(delay, settings, noise);
    Sound click = Click(kSecond);
    Play(delay, settings, click);
    const auto lands = static_cast<size_t>(std::lround(to * kRate));
    EXPECT_EQ(click[lands], 1.0f) << from << " to " << to;
  }
}

// Such as a preset picked while the song is stopped.
TEST(DelayTest, WithNothingToHearANewTimeIsThereAtOnce) {
  Delay delay = Ready();
  Sound sound = Noise(kSecond, 0.5f);
  sound.resize(8 * kSecond);
  Play(delay, {.time_s = 1.0f, .feedback = 0.1f}, sound);
  Sound click = Click(kSecond);
  Play(delay, {.time_s = 0.25f, .feedback = 0.1f, .mix = 1.0f}, click);
  EXPECT_NEAR(click[12000], 1.0f, 0.001f);
  // But the last of the sound, still on its way out, slides.
  Sound tone = Sine(kSecond, 200.0f, 0.5f), silence(kSecond / 2);
  delay = Ready();
  Play(delay, {.time_s = 1.0f, .feedback = 0.0f, .mix = 1.0f}, tone);
  Play(delay, {.time_s = 0.25f, .feedback = 0.0f, .mix = 1.0f}, silence);
  EXPECT_GT(Peak(silence), 0.4f);
}

TEST(DelayTest, NoOtherControlClicks) {
  constexpr float kHz = 100.0f;
  const float step = LargestStep(Sine(kSecond, kHz, 0.5f));
  const DelaySettings before{.time_s = 0.1023f, .feedback = 0.3f, .mix = 0.5f};
  const std::vector<std::pair<const char*, std::function<void(DelaySettings&)>>> changes{
      {"feedback", [](auto& s) { s.feedback = 0.8f; }},
      {"low cut", [](auto& s) { s.low_cut_hz = 1000.0f; }},
      {"high cut", [](auto& s) { s.high_cut_hz = 200.0f; }},
      {"ping-pong", [](auto& s) { s.ping_pong = true; }},
      {"mix", [](auto& s) { s.mix = 1.0f; }},
      {"bypass", [](auto& s) { s.bypassed = true; }}};
  for (const auto& [name, change] : changes) {
    auto after = before;
    change(after);
    for (const auto& [first, second] : {std::pair(before, after), {after, before}}) {
      Delay delay = Ready();
      Sound left = Sine(2 * kSecond, kHz, 0.5f), right = Sine(2 * kSecond, kHz, 0.1f);
      delay.Process(first, left.data(), right.data(), kSecond);
      delay.Process(second, left.data() + kSecond, right.data() + kSecond, 9600);
      for (const Sound& side : {left, right})
        EXPECT_LE(LargestStep(Part(side, kSecond - 1, 9600)), 3.0f * step) << name;
    }
  }
}

TEST(DelayTest, MovingACutThatIsOnDoesNotClick) {
  const float step = LargestStep(Sine(kSecond, 100.0f, 0.5f));
  for (float DelaySettings::*cut : {&DelaySettings::low_cut_hz, &DelaySettings::high_cut_hz})
    for (const auto& [from, to] : {std::pair(100.0f, 1000.0f), {1000.0f, 100.0f}}) {
      Delay delay = Ready();
      DelaySettings settings{.time_s = 0.1f, .feedback = 0.0f, .mix = 1.0f};
      Sound tone = Sine(2 * kSecond, 100.0f, 0.5f);
      settings.*cut = from;
      delay.Process(settings, tone.data(), nullptr, kSecond);
      settings.*cut = to;
      delay.Process(settings, tone.data() + kSecond, nullptr, kSecond);
      EXPECT_LE(LargestStep(Part(tone, kSecond - 1, kSecond)), 2.5f * step) << from << to;
    }
}

TEST(DelayTest, ABypassLeavesTheSoundAloneAndTheRepeatsGoOnUnheard) {
  const Sound noise = Noise(2000, 0.9f);
  EXPECT_EQ(Delayed(noise, {.time_s = 0.01f, .bypassed = true}), noise);
  Delay delay = Ready();
  Sound click = Click(kSecond / 2), after(kSecond);
  Play(delay, {.time_s = 1.0f, .mix = 1.0f, .bypassed = true}, click);
  Play(delay, {.time_s = 1.0f, .mix = 1.0f}, after);
  EXPECT_NEAR(after[kSecond / 2], 1.0f, 1e-3f);
}

TEST(DelayTest, AfterAResetItIsAsGoodAsNew) {
  const DelaySettings old{.time_s = 0.02f,
                          .feedback = 1.0f,
                          .low_cut_hz = 500.0f,
                          .high_cut_hz = 900.0f,
                          .ping_pong = true,
                          .mix = 1.0f};
  const std::vector<DelaySettings> next{
      {.time_s = 0.03f}, {.time_s = 0.03f, .low_cut_hz = 80.0f, .high_cut_hz = 5000.0f}};
  Delay used = Ready(), fresh = Ready();
  Sound left = Noise(kSecond, 0.9f), right = left;
  Play(used, old, left, &right);
  used.Reset();
  for (const auto& settings : next) {
    Sound a = Noise(9600, 0.5f), b = a;
    Play(used, settings, a);
    Play(fresh, settings, b);
    EXPECT_EQ(a, b);
  }
}

TEST(DelayTest, TheTailIsAsLongAsTheRepeatsAreHeard) {
  for (float feedback : {0.0f, 0.3f, 0.5f, 0.9f}) {
    const DelaySettings settings{.time_s = 0.02f, .feedback = feedback, .mix = 1.0f};
    const auto tail = static_cast<size_t>(std::lround(Delay::Tail(settings) * kRate));
    const Sound out = Delayed(Click(tail + kSecond), settings);
    const Sound rest = Part(out, tail + 1, kSecond - 1);
    EXPECT_LT(Peak(rest), 1e-4f) << feedback;
    EXPECT_GE(Peak(Part(out, tail - 960, 962)), 1e-4f)
        << feedback << " is longer than it has to be";
  }
  constexpr double kForever = std::numeric_limits<double>::infinity();
  EXPECT_EQ(Delay::Tail({.feedback = 1.0f}), kForever);
  EXPECT_EQ(Delay::Tail({.time_s = 4.0f, .feedback = 0.9995f}), kForever);
}

TEST(DelayTest, TheTailHasRoomForTheCutsToRing) {
  const auto left = [](const Sound& sound, const DelaySettings& settings) {
    const auto tail = static_cast<size_t>(std::lround(Delay::Tail(settings) * kRate));
    Sound out = sound;
    out.resize(sound.size() + tail + kSecond);
    out = Delayed(out, settings);
    return Peak(Part(out, sound.size() + tail, kSecond));
  };
  for (float time : {0.001f, 0.1f})
    for (float feedback : {0.0f, 0.7f})
      for (const auto& [low, high] : {std::pair(0.0f, 200.0f),
                                      {0.0f, 15000.0f},
                                      {0.0f, 19990.0f},
                                      {21.0f, 0.0f},
                                      {500.0f, 0.0f},
                                      {21.0f, 200.0f}}) {
        const DelaySettings settings{.time_s = time,
                                     .feedback = feedback,
                                     .low_cut_hz = low,
                                     .high_cut_hz = high,
                                     .mix = 1.0f};
        EXPECT_LT(left(Click(1), settings), 1e-4f) << time << " " << feedback << low << high;
        // What is held piles up with feedback, so there is more to lose.
        EXPECT_LT(left(Sound(kSecond / 4, 1.0f), settings), 4e-4f)
            << time << " " << feedback << low << high;
      }
}

TEST(DelayTest, TheTailAfterAChangeHasRoomForWhatWasOnItsWay) {
  const std::vector<DelaySettings> all{
      {.time_s = 0.2f, .feedback = 0.0f, .mix = 1.0f},
      {.time_s = 0.001f, .feedback = 0.0f, .mix = 1.0f},
      {.time_s = 0.001f, .feedback = 0.8f, .mix = 1.0f},
      {.time_s = 0.1f, .feedback = 0.6f, .mix = 1.0f},
      {.time_s = 0.05f, .feedback = 0.6f, .high_cut_hz = 200.0f, .mix = 1.0f},
      {.time_s = 0.05f, .feedback = 0.6f, .low_cut_hz = 21.0f, .ping_pong = true, .mix = 1.0f}};
  for (size_t from = 0; from < all.size(); ++from)
    for (size_t to = 0; to < all.size(); ++to) {
      Delay delay = Ready();
      // The last sample, so all of it is still to come.
      Sound click(512);
      click.back() = 1.0f;
      Play(delay, all[from], click);
      // It may have been part of the way to another time.
      for (int blocks : {0, 1, 8}) {
        Delay now = delay;
        Sound silence(static_cast<size_t>(blocks) * 512);
        Play(now, all[to], silence);
        const double seconds = Delay::TailAfterAChange(all[to], now.behind_s());
        const auto tail = static_cast<size_t>(std::lround(seconds * kRate));
        Sound out(tail + kSecond / 4);
        Play(now, all[to], out);
        EXPECT_LT(Peak(Part(out, tail, kSecond / 4)), 1e-4f) << from << to << " " << blocks;
      }
    }
}

TEST(DelayTest, NothingBrokenStaysInTheLine) {
  constexpr float kInfinity = std::numeric_limits<float>::infinity();
  Sound sound = Noise(kSecond, 0.5f);
  sound[10] = std::numeric_limits<float>::quiet_NaN();
  sound[20] = kInfinity;
  sound[30] = -kInfinity;
  sound[40] = 1e30f;
  const Sound out = Delayed(sound, {.time_s = 0.01f,
                                    .feedback = 1.0f,
                                    .low_cut_hz = 20.0f,
                                    .high_cut_hz = 20000.0f,
                                    .mix = 1.0f});
  for (float s : out) ASSERT_TRUE(std::isfinite(s));
  EXPECT_LE(Peak(out), 4.0f);
}

}  // namespace
}  // namespace audio
