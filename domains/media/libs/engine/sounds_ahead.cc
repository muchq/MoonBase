#include "domains/media/libs/engine/sounds_ahead.h"

#include <algorithm>
#include <map>
#include <set>

namespace engine {

void AddAhead(const std::vector<PlacedSound>& sounds, const TempoMap& tempo, double from,
              double length, std::vector<Ahead>& to) {
  for (const auto& [recording, at, ticks, into, repeats] : sounds) {
    if (recording->pieces == nullptr) continue;
    const double start = tempo.SecondsAt(static_cast<double>(at));
    const double begin = std::max(from, start);
    const double end = std::min(from + length, tempo.SecondsAt(static_cast<double>(at + ticks)));
    if (begin >= end) continue;
    const auto& sound = recording->pieces;
    const auto all = sound->samples();
    const auto round = repeats ? (recording->round > 0 ? recording->round : all) : 0;
    // One sample more on each side, for how those times are rounded.
    const auto first = std::max<std::int64_t>(
        0, static_cast<std::int64_t>((into + begin - start) * recording->rate) - 1);
    const auto last = static_cast<std::int64_t>((into + end - start) * recording->rate) + 2;
    for (auto sample = first; sample < last;) {
      const auto place = round > 0 ? sample % round : sample;
      if (place >= all) {  // Silent, or the end of a round that is a little longer.
        if (round == 0) break;
        sample += round - place;
        continue;
      }
      const auto piece = place / LongSound::kPiece;
      to.push_back(
          {static_cast<double>(sample - first) / recording->rate + begin - from, sound, piece});
      const auto next = std::min((piece + 1) * LongSound::kPiece, all) - place;
      sample += next;
      if (round > 0 && sample - first > round + LongSound::kPiece) break;  // It has all of it.
    }
  }
  std::ranges::stable_sort(to, {}, &Ahead::wait);
}

void KeepOnly(const std::vector<Ahead>& kept, const std::vector<std::shared_ptr<LongSound>>& sounds,
              std::chrono::milliseconds stays) {
  std::map<const LongSound*, std::set<std::int64_t>> pieces;
  for (const auto& each : kept) pieces[each.sound.get()].insert(each.piece);
  for (const auto& sound : sounds) sound->Keep(pieces[sound.get()], stays);
}

}  // namespace engine
