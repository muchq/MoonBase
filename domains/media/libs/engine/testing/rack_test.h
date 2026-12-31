#ifndef DOMAINS_MEDIA_LIBS_ENGINE_TESTING_RACK_TEST_H
#define DOMAINS_MEDIA_LIBS_ENGINE_TESTING_RACK_TEST_H

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <functional>
#include <span>
#include <thread>
#include <vector>

#include "domains/media/libs/engine/board.h"
#include "domains/media/libs/engine/rack.h"
#include "domains/media/libs/engine/testing/instrument.h"

namespace engine::testing {

inline constexpr int kBlock = 64;
inline constexpr double kHalf = -6.020599913279624;  // Decibels.

using Sides = std::array<float, 2>;

// Holds a level for as long as it has a note. The right has half of it.
class Tone final : public Instrument {
 public:
  explicit Tone(float level, int latency = 0, int channels = 2)
      : Instrument(channels), level_(level) {
    setLatencySamples(latency);
  }
  void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override {
    for (const auto event : midi) held_ = event.getMessage().isNoteOn();
    for (int c = 0; c < audio.getNumChannels(); ++c)
      juce::FloatVectorOperations::fill(audio.getWritePointer(c),
                                        held_ ? level_ / static_cast<float>(c + 1) : 0.0f,
                                        audio.getNumSamples());
  }

 private:
  const float level_;
  bool held_ = false;
};

// A low tone, so that a jump in time is one in the sound too.
class Hum final : public Instrument {
 public:
  void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer&) override {
    for (int i = 0; i < audio.getNumSamples(); ++i, ++at_)
      for (int c = 0; c < 2; ++c)
        audio.setSample(c, i, 0.25f * static_cast<float>(std::sin(at_ * 0.006)));
  }

 private:
  int at_ = 0;
};

// Multiplies by one number and adds another, late.
class Effect final : public Instrument {
 public:
  explicit Effect(float times, float plus = 0.0f, int late = 0, int in = 2, int out = 2)
      : Instrument(in, out), times_(times), plus_(plus) {
    BeLate(late);
  }
  void BeLate(int samples) {
    late_ = samples;
    setLatencySamples(samples);
  }
  void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override {
    events += midi.getNumEvents();
    ++blocks;
    const auto size = kept_[0].size();
    for (int i = 0; i < audio.getNumSamples(); ++i, ++at_)
      for (int c = 0; c < audio.getNumChannels(); ++c) {
        auto& kept = kept_[static_cast<size_t>(std::min(c, 1))];
        kept[at_ % size] = audio.getSample(c, i);
        audio.setSample(c, i,
                        kept[(at_ + size - static_cast<size_t>(late_)) % size] * times_ + plus_);
      }
  }
  void reset() override {
    for (auto& kept : kept_) std::ranges::fill(kept, 0.0f);
    ++resets;
  }
  int events = 0, blocks = 0, resets = 0;

 private:
  const float times_, plus_;
  std::atomic<int> late_ = 0;
  std::array<std::array<float, 4096>, 2> kept_{};
  size_t at_ = 0;
};

// What a rack plays, block by block.
class RackTest : public ::testing::Test {
 protected:
  RackTest() { rack.Prepare(48000, kBlock); }

  void Press(int track) { rack.Send(track, juce::MidiMessage::noteOn(1, 60, juce::uint8{100})); }
  void LetGo(int track) { rack.Send(track, juce::MidiMessage::noteOff(1, 60)); }
  // Plays on, and keeps what it hears.
  void Hear(int blocks = 1, std::span<const Rack::Tap> taps = {}) {
    for (int i = 0; i < blocks; ++i) {
      std::array<std::array<float, kBlock>, 2> audio;
      const std::array out{audio[0].data(), audio[1].data()};
      rack.Play(out.data(), 2, kBlock, 0.0, taps);
      for (size_t c = 0; c < 2; ++c)
        heard[c].insert(heard[c].end(), audio[c].begin(), audio[c].end());
    }
  }
  // Once any change is over.
  Sides Settles() {
    Hear(100);
    return {heard[0].back(), heard[1].back()};
  }
  // The greatest difference between neighbours.
  float Jump() const {
    float jump = 0.0f;
    for (const auto& side : heard)
      for (size_t i = 1; i < side.size(); ++i)
        jump = std::max(jump, std::abs(side[i] - side[i - 1]));
    return jump;
  }
  // Where each click began on the left.
  std::vector<int> Clicks() const {
    std::vector<int> at;
    for (size_t i = 0; i < heard[0].size(); ++i)
      if (heard[0][i] != 0.0f) at.push_back(static_cast<int>(i));
    return at;
  }
  // Plays on another thread while `change` runs, as that may wait for it.
  void While(const std::function<void()>& change) {
    std::atomic<bool> done = false;
    std::thread audio([&] {
      while (!done) {
        Hear();
        std::this_thread::sleep_for(std::chrono::microseconds(100));
      }
      Hear(100);
    });
    change();
    done = true;
    audio.join();
  }

  std::array<std::vector<float>, 2> heard;
  Board board{};
  Rack rack{board};
};

}  // namespace engine::testing

#endif
