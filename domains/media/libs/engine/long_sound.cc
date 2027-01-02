#include "domains/media/libs/engine/long_sound.h"

#include <algorithm>
#include <utility>

namespace engine {

LongSound::LongSound(std::int64_t samples, int channels, Fill fill)
    : samples_(samples),
      channels_(channels),
      fill_(std::move(fill)),
      pieces_(static_cast<size_t>((samples + kPiece - 1) / kPiece)) {}

LongSound::~LongSound() {
  for (const auto piece : here_) delete At(piece).load();
}

void LongSound::Read(std::int64_t piece) {
  if (Has(piece)) return;
  const auto first = piece * kPiece;
  auto audio = std::make_unique<juce::AudioBuffer<float>>(
      channels_, static_cast<int>(std::min<std::int64_t>(kPiece, samples_ - first)));
  if (!fill_(first, *audio)) audio->clear();
  here_.insert(piece);
  At(piece) = audio.release();
}

void LongSound::Keep(const std::set<std::int64_t>& pieces) {
  std::erase_if(here_, [&](std::int64_t piece) {
    if (pieces.contains(piece)) return false;
    old_.emplace_back(At(piece).exchange(nullptr));
    return true;
  });
  // Who comes after this finds null where those were.
  if (users_ == 0) old_.clear();
}

}  // namespace engine
