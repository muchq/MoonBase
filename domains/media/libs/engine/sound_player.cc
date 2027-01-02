#include "domains/media/libs/engine/sound_player.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace engine {
namespace {

// How fast what was cut dies away, in seconds: to a third in each of these.
constexpr double kDies = 0.0015;
constexpr float kInaudible = 1e-6f;

// Where a sound is in the song, in samples.
struct Span {
  // With what was read until `moment`.
  Span(const TimedSounds::Each& each, const Samples& by, std::int64_t moment)
      : of(*each.recording),
        use(of.pieces.get()),
        moment(moment),
        begin(by.Of(each.start)),
        // By where its file would begin, so that the parts of one that is cut meet.
        into(begin - by.Of(each.start - std::clamp(each.from, 0.0, kLongestRecording))) {
    // At another rate it would be too fast or too slow.
    all = of.rate == by.rate ? of.samples() : 0;
    if (each.repeats && all > 0) round = of.round > 0 ? of.round : all;
    end = round > 0 ? by.Of(each.end)
                    : std::min(by.Of(each.end), begin + std::max<std::int64_t>(0, all - into));
  }

  struct Piece {
    const juce::AudioBuffer<float>* audio;  // Null if it has yet to be read.
    std::int64_t at, left;                  // How many there are in one piece from there.
  };
  // From `place` in the file to `end`.
  Piece Plain(std::int64_t place, std::int64_t end) const {
    if (of.pieces == nullptr || place >= end) return {&of.audio, place, end - place};
    const auto at = place % LongSound::kPiece;
    return {of.pieces->Get(place / LongSound::kPiece, moment), at,
            std::min(LongSound::kPiece - at, end - place)};
  }
  Piece PieceAt(std::int64_t sample) const {
    const auto place = into + sample - begin;
    if (round == 0) return Plain(place, all);
    const auto now = place % round, edge = std::int64_t{of.seam.getNumSamples() / 2};
    if (now < edge) return {&of.seam, edge + now, edge - now};
    if (now < round - edge) return Plain(now, round - edge);
    return {&of.seam, now - (round - edge), 2 * edge - (now - (round - edge))};
  }
  bool Has(std::int64_t sample) const { return PieceAt(sample).audio != nullptr; }
  float At(std::int64_t sample, size_t side) const {
    const auto piece = PieceAt(sample);
    return piece.left > 0 && piece.audio ? *From(piece, side) : 0.0f;
  }
  // What would sound next if nothing ended, or much the same if that isn't there.
  float Next(std::int64_t sample, size_t side) const {
    return Has(sample) || sample == begin ? At(sample, side) : At(sample - 1, side);
  }
  static const float* From(const Piece& piece, size_t side) {
    return piece.audio->getReadPointer(
        std::min(static_cast<int>(side), piece.audio->getNumChannels() - 1),
        static_cast<int>(piece.at));
  }

  const Recording& of;
  const LongSound::Use use;
  const std::int64_t moment;
  std::int64_t begin, into, end, all;
  std::int64_t round = 0;  // How long each is, if it repeats.
};

}  // namespace

TimedSounds::TimedSounds(std::vector<PlacedSound> sounds, const TempoMap& tempo) {
  for (auto& [recording, at, length, from, repeats] : sounds)
    all.push_back({std::move(recording), tempo.SecondsAt(static_cast<double>(at)),
                   tempo.SecondsAt(static_cast<double>(at + length)), from, repeats});
  std::ranges::stable_sort(all, {}, &Each::start);
  for (const auto& each : all)
    ends.push_back(ends.empty() ? each.end : std::max(ends.back(), each.end));
}

bool SoundPlayer::Play(const TimedSounds& sounds, int edit, std::int64_t first, const Samples& by,
                       bool plays, float* const* to, int samples) ENGINE_NONBLOCKING {
  // What was lacking can have come, so then all of it begins again.
  const bool goes_on =
      plays == plays_ && !lacks_ && (!plays || (edit == edit_ && first == next_ && by == by_));
  if (!goes_on)
    for (size_t c = 0; c < 2; ++c) left_[c] += ahead_[c];
  const std::int64_t last = first + samples;
  plays_ = plays;
  edit_ = edit;
  by_ = by;
  next_ = last;
  ahead_ = {};
  lacks_ = false;
  bool whole = true;
  const auto moment = LongSound::Now();

  // Calls `with` for each that touches what is from `begin` to `end`, both included.
  const auto each = [&](std::int64_t begin, std::int64_t end, const auto& with) {
    if (!plays) return;
    const auto skipped = std::ranges::partition_point(
        sounds.ends, [&](double latest) { return by.Of(latest) < begin; });
    // In seconds, as there can be many that are over under a long one.
    const double over = by.origin + static_cast<double>(begin - 1) / by.rate;
    for (auto i = static_cast<size_t>(skipped - sounds.ends.begin()); i < sounds.all.size(); ++i) {
      if (sounds.all[i].end < over) continue;
      if (by.Of(sounds.all[i].start) > end) return;
      const Span span(sounds.all[i], by, moment);
      if (span.begin < span.end && span.end >= begin) with(span);
    }
  };
  const float keeps = static_cast<float>(std::exp(-1.0 / (kDies * by.rate)));
  for (auto at = first; at < last;) {
    // All of it from here to `next` is in one piece.
    auto next = last;
    Sides cut{};
    lacks_ = false;
    each(at, last, [&](const Span& span) {
      for (const auto edge : {span.begin, span.end})
        if (edge > at) next = std::min(next, edge);
      if (span.begin <= at && span.end > at) next = std::min(next, at + span.PieceAt(at).left);
      const bool jumps = at == first && !goes_on;  // What ended there is in `left_` already.
      const bool ends = !jumps && span.end == at;
      // One from the middle of its file, or where the song begins, comes up as the rest dies away.
      const bool begins =
          span.begin == at ? span.into > 0 : jumps && span.begin < at && span.end > at;
      const bool was = at == first || (span.begin < at && span.Has(at - 1));
      if ((ends && was) || begins)
        for (size_t c = 0; c < 2; ++c) cut[c] += ends ? span.Next(at, c) : -span.At(at, c);
      if (jumps || span.begin >= at || span.end <= at) return;
      // Nor does it click where a piece is lacking.
      const bool is = span.Has(at);
      if (was != is)
        for (size_t c = 0; c < 2; ++c) cut[c] += is ? -span.At(at, c) : span.Next(at, c);
    });
    const int length = static_cast<int>(next - at);
    each(at, at, [&](const Span& span) {
      if (span.end == at) return;
      const auto piece = span.PieceAt(at);
      if (piece.audio == nullptr) {
        lacks_ = true;
        whole = false;
        return;
      }
      for (size_t c = 0; c < 2; ++c)
        juce::FloatVectorOperations::add(to[c] + (at - first), Span::From(piece, c), length);
    });
    for (size_t c = 0; c < 2; ++c) {
      float& left = left_[c];
      left += cut[c];
      for (float* sample = to[c] + (at - first); left != 0.0f && sample < to[c] + (next - first);
           ++sample) {
        *sample += left;
        left *= keeps;
        if (std::abs(left) < kInaudible) left = 0.0f;
      }
    }
    at = next;
  }
  each(last, last, [&](const Span& span) {
    if (span.begin < last && span.Has(last - 1))
      for (size_t c = 0; c < 2; ++c) ahead_[c] += span.Next(last, c);
  });
  return whole;
}

}  // namespace engine
