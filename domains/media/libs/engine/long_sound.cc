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
  for (const auto& [piece, last] : here_) delete At(piece).load();
}

bool LongSound::Read(std::int64_t piece) {
  if (const auto* const held = At(piece).load()) return held->read;
  const auto first = piece * kPiece;
  auto held = std::make_unique<Held>();
  held->audio.setSize(channels_,
                      static_cast<int>(std::min<std::int64_t>(kPiece, samples_ - first)));
  held->read = fill_(first, held->audio);
  const bool read = held->read;
  here_[piece] = std::chrono::steady_clock::now();
  held->since = now_ + 1;
  At(piece) = held.release();
  ++now_;  // After that, or it could be there for one who looks twice at the same moment.
  return read;
}

void LongSound::Keep(const std::set<std::int64_t>& pieces, std::chrono::milliseconds stays) {
  const auto now = std::chrono::steady_clock::now();
  std::erase_if(here_, [&](auto& each) {
    auto& [piece, last] = each;
    if (pieces.contains(piece)) last = now;
    if (pieces.contains(piece) || now - last < stays) return false;
    old_.emplace_back(At(piece).exchange(nullptr));
    return true;
  });
  // Who comes after this finds null where those were.
  if (users_ == 0) old_.clear();
}

}  // namespace engine
