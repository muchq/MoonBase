#ifndef DOMAINS_MEDIA_LIBS_AUDIO_DSP_SPECTRUM_H
#define DOMAINS_MEDIA_LIBS_AUDIO_DSP_SPECTRUM_H

#include <array>
#include <atomic>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace audio {

// The last of what was played, for another thread to draw. One thread adds, without
// waiting, and any may look. A look while more is added may have a few samples that are
// newer than the rest, which a picture doesn't show.
class Recent {
 public:
  static constexpr size_t kSize = 1 << 15;

  // `right` is null for mono.
  void Add(const float* left, const float* right, int samples);
  // The newest, oldest first, with the left as the real part and the right as the other.
  // As many as `sound` holds, which is up to half of kSize.
  void Read(std::span<std::complex<float>> sound) const;
  // Changes whenever something is added.
  std::uint32_t count() const { return count_.load(std::memory_order_acquire); }

 private:
  std::array<std::atomic<float>, kSize> left_{}, right_{};
  std::atomic<std::uint32_t> count_{0};
};

// In place. The size must be a power of two.
void Fourier(std::span<std::complex<float>> sound);

// How loud each part of the sound is, to draw. Up at once, and down slowly.
class Spectrum {
 public:
  static constexpr size_t kPoints = 121;  // Twelve an octave, for ten octaves.
  static constexpr float kFloorDb = -72.0f;
  static constexpr float kFallDb = 30.0f;  // A second.

  Spectrum();

  static float Hz(size_t point);
  // Moves on by `seconds`, and returns whether anything changed. While nobody is `looking` it
  // only falls, which costs next to nothing, and leaves the newest sound for when somebody is.
  bool Update(const Recent& recent, float sample_rate, float seconds, bool looking = true);
  // Of a sixth of an octave round each point: a full-scale sine is at 0 dB, and pink
  // noise is flat, but for the lowest notes, which are too close to tell apart.
  const std::array<float, kPoints>& db() const { return db_; }

 private:
  std::array<float, kPoints> db_;
  std::vector<std::complex<float>> sound_;
  std::uint32_t count_ = 0;
  float since_ = 1.0f;   // Seconds without anything new.
  bool unseen_ = false;  // Whether the newest is still to be looked at,
  float fallen_ = 0.0f;  // and how far it would have come down by now, in dB.
};

}  // namespace audio

#endif
