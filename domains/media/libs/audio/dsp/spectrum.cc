#include "domains/media/libs/audio/dsp/spectrum.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace audio {
namespace {

constexpr float kLoudest = 10'000.0f;  // So that nothing overflows.
constexpr float kGone = 0.2f;          // Seconds, which is longer than between any blocks.

float Sane(float sample) {
  return std::isnan(sample) ? 0.0f : std::clamp(sample, -kLoudest, kLoudest);
}

}  // namespace

void Recent::Add(const float* left, const float* right, int samples) {
  std::uint32_t at = count_.load(std::memory_order_relaxed);
  for (int i = 0; i < samples; ++i, ++at) {
    left_[at % kSize].store(left[i], std::memory_order_relaxed);
    right_[at % kSize].store(right != nullptr ? right[i] : left[i], std::memory_order_relaxed);
  }
  count_.store(at, std::memory_order_release);
}

void Recent::Read(std::span<std::complex<float>> sound) const {
  std::uint32_t at = count() - static_cast<std::uint32_t>(sound.size());
  for (auto& sample : sound) {
    sample = {left_[at % kSize].load(std::memory_order_relaxed),
              right_[at % kSize].load(std::memory_order_relaxed)};
    ++at;
  }
}

void Fourier(std::span<std::complex<float>> sound) {
  const size_t size = sound.size();
  for (size_t i = 1, j = 0; i < size; ++i) {
    size_t bit = size >> 1;
    for (; (j & bit) != 0; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) std::swap(sound[i], sound[j]);
  }
  for (size_t half = 1; half < size; half *= 2) {
    const auto step = std::polar(1.0, -std::numbers::pi / static_cast<double>(half));
    std::complex<double> exact = 1.0;
    for (size_t k = 0; k < half; ++k, exact *= step) {
      const auto turn = std::complex<float>(exact);
      for (size_t i = k; i < size; i += 2 * half) {
        const auto a = sound[i], b = sound[i + half];
        // Written out, as a product of complex numbers looks out for infinities.
        const std::complex<float> c(b.real() * turn.real() - b.imag() * turn.imag(),
                                    b.real() * turn.imag() + b.imag() * turn.real());
        sound[i] = a + c;
        sound[i + half] = a - c;
      }
    }
  }
}

Spectrum::Spectrum() { db_.fill(kFloorDb); }

float Spectrum::Hz(size_t point) { return 20.0f * std::exp2(static_cast<float>(point) / 12.0f); }

bool Spectrum::Update(const Recent& recent, float sample_rate, float seconds, bool looking) {
  const std::uint32_t count = recent.count();
  const float waited = since_;
  since_ = count == count_ ? since_ + seconds : 0.0f;
  count_ = count;
  // It holds between blocks, and makes up for that with the next.
  const float falling = since_ == 0.0f   ? seconds + (waited < kGone ? waited : 0.0f)
                        : since_ < kGone ? 0.0f
                                         : seconds;
  const auto before = db_;
  for (float& db : db_) db = std::max(kFloorDb, db - kFallDb * falling);
  unseen_ |= since_ == 0.0f;
  fallen_ = since_ == 0.0f ? 0.0f : fallen_ + kFallDb * falling;
  if (!looking || !unseen_) return db_ != before;
  unseen_ = false;

  // Near enough a sixth of a second at any rate.
  const size_t size = sample_rate <= 50'000.0f ? Recent::kSize / 4 : Recent::kSize / 2;
  sound_.resize(size);
  recent.Read(sound_);
  const auto length = static_cast<float>(size);
  for (size_t i = 0; i < size; ++i) {
    const float fade =
        0.5f - 0.5f * std::cos(2.0f * std::numbers::pi_v<float> * static_cast<float>(i) / length);
    sound_[i] = {fade * Sane(sound_[i].real()), fade * Sane(sound_[i].imag())};
  }
  Fourier(sound_);

  const auto top = static_cast<int>(size / 2);
  for (size_t point = 0; point < kPoints; ++point) {
    const float middle = Hz(point) / sample_rate * length;
    const float reach = std::max(1.5f, middle * (std::exp2(1.0f / 12.0f) - 1.0f));
    const int first = std::max(1, static_cast<int>(std::lround(middle - reach)));
    const int last = std::min(top, static_cast<int>(std::lround(middle + reach)));
    // Of the two sides together, which are in what turns each way.
    double power = 0.0;
    for (int bin = first; bin <= last; ++bin)
      power += std::norm(sound_[static_cast<size_t>(bin)]) +
               std::norm(sound_[size - static_cast<size_t>(bin)]);
    const double full = 3.0 / 8.0 * static_cast<double>(length) * static_cast<double>(length);
    db_[point] =
        std::max(db_[point], static_cast<float>(10.0 * std::log10(power / full + 1e-12)) - fallen_);
  }
  return db_ != before;
}

}  // namespace audio
