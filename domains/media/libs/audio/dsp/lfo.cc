#include "domains/media/libs/audio/dsp/lfo.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "domains/media/libs/audio/dsp/oscillator.h"

namespace audio {
namespace {

// The LFO, between -1 and 1. The triangle starts from 0, going up.
float Swing(LfoShape shape, float phase, float held) {
  switch (shape) {
    case LfoShape::kTriangle:
      return WaveShape(Wave::kTriangle, phase < 0.75f ? phase + 0.25f : phase - 0.75f, 0.5f);
    case LfoShape::kSquare:
      return WaveShape(Wave::kPulse, phase, 0.5f);
    case LfoShape::kSawUp:
      return WaveShape(Wave::kSaw, phase, 0.5f);
    case LfoShape::kSawDown:
      return -WaveShape(Wave::kSaw, phase, 0.5f);
    case LfoShape::kRandom:
      return held;
  }
  return 0.0f;
}

}  // namespace

float Lfo::Draw() {
  constexpr auto kMost = static_cast<float>(std::minstd_rand::max());
  return 2.0f * static_cast<float>(random_()) / kMost - 1.0f;
}

// Picked by the cycle, so that a bounce gets the levels you heard.
void Lfo::HoldTheSongs() {
  // SplitMix64's mixer: neighbours come out unalike.
  auto bits = static_cast<std::uint64_t>(cycle_) * 0x9e3779b97f4a7c15u;
  bits = (bits ^ (bits >> 30)) * 0xbf58476d1ce4e5b9u;
  bits = (bits ^ (bits >> 27)) * 0x94d049bb133111ebu;
  bits ^= bits >> 31;
  held_ = static_cast<float>(static_cast<double>(bits >> 32) / 0x1p31 - 1.0);
}

void Lfo::Follow(const Song& song, int length) {
  if (length == 0) {
    synced_hz_.reset();
    return;
  }
  const double quarters = kNoteLengths[static_cast<size_t>(length)].In(song);
  synced_hz_ = song.bpm / 60.0 / quarters;
  if (!song.position) return;
  const double cycles = *song.position / quarters;
  cycle_ = static_cast<std::int64_t>(std::floor(cycles));
  phase_ = cycles - std::floor(cycles);
  HoldTheSongs();
}

float Lfo::Next(LfoShape shape, float hz, float sample_rate, float smoothing) {
  phase_ += synced_hz_.value_or(static_cast<double>(hz)) / static_cast<double>(sample_rate);
  if (phase_ >= 1.0) {
    phase_ -= 1.0;
    ++cycle_;
    if (synced_hz_) {
      HoldTheSongs();
    } else {
      held_ = Draw();
    }
  }
  const float level = Swing(shape, phase(), held_);
  // No slope moves this far in a sample, so it is a jump. The rest is untouched.
  constexpr float kJump = 0.02f;
  if (std::abs(level - last_) > kJump) behind_ += last_ - level;
  last_ = level;
  behind_ -= smoothing * behind_;
  return std::clamp(level + behind_, -1.0f, 1.0f);
}

float Lfo::Settle() {
  if (synced_hz_) behind_ = 0.0f;
  return std::clamp(last_ + behind_, -1.0f, 1.0f);
}

}  // namespace audio
