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

// What random holds in a cycle of the song. Picked by the cycle, so that a bounce gets
// the levels you heard.
float SongsLevel(std::int64_t cycle) {
  // SplitMix64's mixer: neighbours come out unalike.
  auto bits = static_cast<std::uint64_t>(cycle) * 0x9e3779b97f4a7c15u;
  bits = (bits ^ (bits >> 30)) * 0xbf58476d1ce4e5b9u;
  bits = (bits ^ (bits >> 27)) * 0x94d049bb133111ebu;
  bits ^= bits >> 31;
  return static_cast<float>(static_cast<double>(bits >> 32) / 0x1p31 - 1.0);
}

}  // namespace

float Lfo::Draw() {
  constexpr auto kMost = static_cast<float>(std::minstd_rand::max());
  return 2.0f * static_cast<float>(random_()) / kMost - 1.0f;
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
  held_ = SongsLevel(cycle_);
}

float Lfo::Next(LfoShape shape, float hz, float sample_rate, float smoothing) {
  phase_ += synced_hz_.value_or(static_cast<double>(hz)) / static_cast<double>(sample_rate);
  if (phase_ >= 1.0) {
    phase_ -= 1.0;
    ++cycle_;
    if (synced_hz_) {
      held_ = SongsLevel(cycle_);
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

float Lfo::Settle(LfoShape shape, float sample_rate, float smoothing) {
  if (synced_hz_) {
    behind_ = 0.0f;
    const double samples = static_cast<double>(sample_rate) / *synced_hz_;  // In a cycle.
    // Shapes jump at the start of a cycle and half way. Back over those until what is
    // left of one is too little to matter.
    const int latest = phase_ < 0.5 ? 0 : 1;
    for (int half = latest; half > latest - 64; --half) {
      const double ago = std::floor((phase_ - half / 2.0) * samples);
      const float left = std::pow(1.0f - smoothing, static_cast<float>(ago) + 1.0f);
      if (left < 1e-4f) break;
      const bool halfway = half % 2 != 0;
      const std::int64_t cycle = cycle_ + (half - (halfway ? 1 : 0)) / 2;
      const float before = halfway
                               ? Swing(shape, std::nextafter(0.5f, 0.0f), SongsLevel(cycle))
                               : Swing(shape, std::nextafter(1.0f, 0.0f), SongsLevel(cycle - 1));
      behind_ += left * (before - Swing(shape, halfway ? 0.5f : 0.0f, SongsLevel(cycle)));
    }
  }
  return std::clamp(last_ + behind_, -1.0f, 1.0f);
}

}  // namespace audio
