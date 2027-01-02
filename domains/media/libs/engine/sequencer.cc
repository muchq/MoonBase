#include "domains/media/libs/engine/sequencer.h"

#include <limits>
#include <span>

namespace engine {
namespace {

constexpr int kEventSize = 3 + sizeof(juce::int32) + sizeof(juce::uint16);  // In a MidiBuffer.

}  // namespace

Cues Compile(const std::vector<Note>& notes, const TempoMap& tempo) {
  Cues cues;
  cues.all.reserve(notes.size());
  for (const auto& note : notes) {
    if (note.key > 127 || note.velocity < 1 || note.velocity > 127 || note.start < 0) continue;
    const auto start = static_cast<double>(note.start);
    const auto length = static_cast<double>(std::max(note.length, Tick{0}));
    cues.all.push_back({note.start, tempo.SecondsAt(start), tempo.SecondsAt(start + length),
                        note.key, note.velocity});
  }
  std::ranges::stable_sort(cues.all, {}, &Cue::at);
  for (int order = 0; auto& cue : cues.all) cue.order = order++;
  cues.by_key = cues.all;
  std::ranges::stable_sort(cues.by_key, {}, &Cue::key);
  return cues;
}

void Clock::Start(const TempoMap& tempo, double tick) {
  origin_ = tempo.SecondsAt(tick);
  tick_ = tick;
  // It may have stopped here, just past a cue that lands on this sample.
  from_ = next_ = tempo.TickAt(origin_ - Samples::kHalf / rate_);
  played_ = 0;
}

void Clock::Retime(const TempoMap& tempo, double rate) {
  const double next = next_;
  rate_ = rate;
  Start(tempo, tick_);
  from_ = next_ = next;
}

void Clock::Wrap(double end, double start, Tick at) {
  origin_ = start + (seconds() - end);
  from_ = next_ = tick_ = static_cast<double>(at);
  played_ = 0;
}

void Clock::Advance(const TempoMap& tempo, int samples) {
  played_ += samples;
  tick_ = tempo.TickAt(seconds());
  // A cue lands on the nearest sample, so what comes next begins up to half of one before it.
  next_ = std::max(from_, tempo.TickAt(seconds() - Samples::kHalf / rate_));
}

void NotePlayer::Play(const Cues& cues, const Clock& clock, int samples,
                      juce::MidiBuffer& out) ENGINE_NONBLOCKING {
  const auto now = clock.played(), end = now + samples;
  const auto next =
      std::ranges::partition_point(cues.all, [&](const Cue& cue) { return clock.IsPast(cue); });
  for (auto cue = next; cue != cues.all.end(); ++cue) {
    const auto start = clock.SampleOf(cue->start);
    if (start >= end) break;
    if (!Begin(*cue, start, clock, out)) break;
  }
  EndBy(end - 1, now, out);
}

void NotePlayer::Hold(const Cues& cues, const Clock& clock,
                      juce::MidiBuffer& out) ENGINE_NONBLOCKING {
  std::array<const Cue*, 128> held;
  size_t count = 0;
  for (std::uint8_t key = 0; key < held.size(); ++key) {
    const auto next = std::ranges::partition_point(cues.by_key, [&](const Cue& cue) {
      return cue.key < key || (cue.key == key && clock.IsPast(cue));
    });
    // Each ends those before it, as does one that starts right here.
    if (next == cues.by_key.begin() || std::prev(next)->key != key) continue;
    if (next != cues.by_key.end() && next->key == key &&
        clock.SampleOf(next->start) <= clock.played())
      continue;
    if (clock.SampleOf(std::prev(next)->end) > clock.played()) held[count++] = &*std::prev(next);
  }
  const auto all = std::span(held).first(count);
  std::ranges::sort(all, {}, &Cue::order);
  for (const auto* cue : all)
    if (!Begin(*cue, clock.played(), clock, out)) return;
}

bool NotePlayer::Begin(const Cue& cue, std::int64_t start, const Clock& clock,
                       juce::MidiBuffer& out) {
  if (out.data.size() + (2 + static_cast<int>(ends_.size())) * kEventSize > kRoom) return false;
  const auto now = clock.played();
  EndBy(start, now, out);
  auto& ends = ends_[cue.key];
  if (ends != kSilent) End(cue.key, start - now, out);
  const std::array<juce::uint8, 3> on{0x90, cue.key, cue.velocity};
  out.addEvent(on.data(), static_cast<int>(on.size()), static_cast<int>(start - now));
  ends = std::max(clock.SampleOf(cue.end), start + 1);
  began_[cue.key] = cue.at;
  soonest_ = sounding_++ == 0 ? ends : std::min(soonest_, ends);
  return true;
}

void NotePlayer::EndBy(std::int64_t last, std::int64_t now, juce::MidiBuffer& out) {
  if (sounding_ == 0 || soonest_ > last) return;
  soonest_ = std::numeric_limits<std::int64_t>::max();
  for (size_t key = 0; key < ends_.size(); ++key) {
    if (ends_[key] == kSilent) continue;
    if (ends_[key] <= last)
      End(key, ends_[key] - now, out);
    else
      soonest_ = std::min(soonest_, ends_[key]);
  }
}

void NotePlayer::Follow(const Cues& cues, const Clock& clock,
                        juce::MidiBuffer& out) ENGINE_NONBLOCKING {
  if (sounding_ == 0) return;
  soonest_ = 0;
  for (size_t key = 0; key < ends_.size(); ++key) {
    if (ends_[key] == kSilent) continue;
    const auto same = std::ranges::equal_range(cues.by_key, key, {}, &Cue::key);
    // Of several that start at once, the last is what sounds.
    const auto it = std::ranges::equal_range(same, began_[key], {}, &Cue::at);
    ends_[key] = it.empty() ? 0 : clock.SampleOf(it.back().end);
    if (ends_[key] <= clock.played()) End(key, 0, out);
  }
}

void NotePlayer::LetGo(juce::MidiBuffer& out) ENGINE_NONBLOCKING {
  if (sounding_ == 0) return;
  for (size_t key = 0; key < ends_.size(); ++key)
    if (ends_[key] != kSilent) End(key, 0, out);
}

void NotePlayer::Forget() {
  ends_.fill(kSilent);
  sounding_ = 0;
}

void NotePlayer::End(size_t key, std::int64_t at, juce::MidiBuffer& out) {
  const std::array<juce::uint8, 3> off{0x80, static_cast<juce::uint8>(key), 0};
  out.addEvent(off.data(), static_cast<int>(off.size()), static_cast<int>(at));
  ends_[key] = kSilent;
  --sounding_;
}

bool AnySound(const std::vector<Note>& notes, const TempoMap& tempo, double rate, Loop part) {
  const auto cues = Compile(notes, tempo);
  Clock clock(rate);
  clock.Start(tempo, static_cast<double>(part.start));
  juce::MidiBuffer held;
  NotePlayer().Hold(cues, clock, held);
  const auto next =
      std::ranges::partition_point(cues.all, [&](const Cue& cue) { return clock.IsPast(cue); });
  return !held.isEmpty() || (next != cues.all.end() && next->at < part.end);
}

}  // namespace engine
