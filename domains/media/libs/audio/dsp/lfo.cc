#include "domains/media/libs/audio/dsp/lfo.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

#include "domains/media/libs/audio/dsp/oscillator.h"

namespace audio {
namespace {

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

// Another number from -1 to 1 for each, and as unlike it.
float Remix(float level) {
  return SongsLevel(static_cast<std::int64_t>(std::bit_cast<std::uint32_t>(level)));
}

float Ease(float along) { return along * along * along * (along * (along * 6.0f - 15.0f) + 10.0f); }

// Perlin's noise, between two places with these slopes. It is 0 at both.
float Noise(float before, float after, float along) {
  return std::lerp(before * along, after * (along - 1.0f), Ease(along));
}

}  // namespace

// Between -1 and 1. The triangle starts from 0, going up.
float Lfo::Swing(LfoShape shape, float phase, const Levels& levels) {
  const auto [third, second, last, held, next] = levels;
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
    case LfoShape::kSmooth:
      return std::lerp(held, next, Ease(phase));
    case LfoShape::kPerlin: {
      // One noise over another twice as fast. That one is set between the cycles, so
      // that they are not both 0 at once.
      const float fast = phase < 0.25f ? Noise(Remix(last), Remix(Remix(held)), 2.0f * phase + 0.5f)
                         : phase < 0.75f
                             ? Noise(Remix(Remix(held)), Remix(held), 2.0f * phase - 0.5f)
                             : Noise(Remix(held), Remix(Remix(next)), 2.0f * phase - 1.5f);
      // It is mostly quiet, so louder, and rounded off at the ends.
      const float wander = 5.0f * (Noise(held, next, phase) + 0.6f * fast);
      return wander / std::sqrt(1.0f + wander * wander);
    }
    case LfoShape::kWalk:
      return std::clamp(0.5f * (third + second + last + held), -1.0f, 1.0f);
    case LfoShape::kCoin:
      return held < 0.0f ? -1.0f : 1.0f;
  }
  return 0.0f;
}

Lfo::Lfo(int which)
    : apart_(std::int64_t{which} << 40),
      random_(1'000'000'007u + static_cast<unsigned>(which)),  // A small one starts small.
      levels_{SongsLevels(0)} {
  levels_[3] = Draw();
  levels_[4] = Draw();
}

Lfo::Levels Lfo::SongsLevels(std::int64_t cycle) const {
  Levels levels;
  for (size_t i = 0; i < levels.size(); ++i)
    levels[i] = SongsLevel(apart_ + cycle - 3 + static_cast<std::int64_t>(i));
  return levels;
}

void Lfo::Advance() {
  ++cycle_;
  if (synced_hz_) {
    levels_ = SongsLevels(cycle_);
  } else {
    std::copy(levels_.begin() + 1, levels_.end(), levels_.begin());
    levels_.back() = Draw();
  }
}

float Lfo::Draw() {
  constexpr auto kMost = static_cast<float>(std::minstd_rand::max());
  return 2.0f * static_cast<float>(random_()) / kMost - 1.0f;
}

void Lfo::Restart() {
  phase_ = 0.0;
  Advance();
}

void Lfo::Finish() { phase_ = std::nextafter(1.0, 0.0); }

void Lfo::Follow(const Song& song, int length, LfoRun run) {
  if (length == 0) {
    synced_hz_.reset();
    return;
  }
  const double quarters = kNoteLengths[static_cast<size_t>(length)].In(song);
  synced_hz_ = song.bpm / 60.0 / quarters;
  if (!song.position || run != LfoRun::kFree) return;
  const double cycles = *song.position / quarters;
  cycle_ = static_cast<std::int64_t>(std::floor(cycles));
  phase_ = cycles - std::floor(cycles);
  levels_ = SongsLevels(cycle_);
}

float Lfo::Next(LfoShape shape, float hz, float sample_rate, float smoothing, LfoRun run) {
  const double increment =
      synced_hz_.value_or(static_cast<double>(hz)) / static_cast<double>(sample_rate);
  phase_ += increment;
  if (phase_ >= 1.0) {
    if (run == LfoRun::kOnce) {
      phase_ = std::nextafter(1.0, 0.0);
    } else {
      phase_ -= 1.0;
      Advance();
    }
  }
  const float level = Swing(shape, phase(), levels_);
  // No slope moves this far in a sample, so it is a jump. The rest is untouched.
  const float jump = std::max(0.02f, 12.0f * static_cast<float>(increment));
  if (std::abs(level - last_) > jump) behind_ += last_ - level;
  last_ = level;
  behind_ -= smoothing * behind_;
  return std::clamp(level + behind_, -1.0f, 1.0f);
}

float Lfo::Settle(LfoShape shape, float sample_rate, float smoothing, LfoRun run) {
  if (run != LfoRun::kFree) {  // It starts here.
    behind_ = 0.0f;
  } else if (synced_hz_) {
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
                               ? Swing(shape, std::nextafter(0.5f, 0.0f), SongsLevels(cycle))
                               : Swing(shape, std::nextafter(1.0f, 0.0f), SongsLevels(cycle - 1));
      behind_ += left * (before - Swing(shape, halfway ? 0.5f : 0.0f, SongsLevels(cycle)));
    }
  }
  return std::clamp(last_ + behind_, -1.0f, 1.0f);
}

}  // namespace audio
