#include "domains/media/apps/studio/take.h"

#include <algorithm>
#include <cmath>

namespace studio {
namespace {

using engine::Note;
using engine::Tick;

// The clip `id` and where it is, if it is still in one place, whole.
std::pair<project::Clip*, project::Place*> WholeClip(project::Track& track, int id) {
  const auto clip = std::ranges::find(track.clips, id, &project::Clip::id);
  const auto place = std::ranges::find(track.places, id, &project::Place::clip);
  if (clip == track.clips.end() || place == track.places.end() || place->offset != 0 ||
      place->length != clip->length ||
      std::ranges::count(track.places, id, &project::Place::clip) != 1)
    return {};
  return {&*clip, &*place};
}

// `notes` count from the start of the song. Returns the clip that they went to.
int Add(project::Track& track, int into, const std::vector<Note>& notes,
        const engine::MeterMap& meters, const std::function<int()>& new_id) {
  auto [clip, place] = WholeClip(track, into);
  if (clip == nullptr) {
    clip = &track.clips.emplace_back();
    clip->id = new_id();
    clip->name = track.name;
    place = &track.places.emplace_back(clip->id, meters.BarAt(notes[0].start).start);
  }
  Tick start = place->start, end = start + clip->length;
  for (const auto& note : notes) {
    start = std::min(start, meters.BarAt(note.start).start);
    end = std::max(end, meters.BarAt(note.start + note.length - 1).end);
  }
  end = std::max(end, start + project::kShortestClip);  // As bars can be shorter.
  auto all = *clip->notes;
  for (auto& note : all) note.start += place->start - start;
  for (auto note : notes) {
    note.start -= start;
    all.push_back(note);
  }
  std::ranges::stable_sort(all, {}, &Note::start);
  clip->notes = std::move(all);
  clip->length = place->length = end - start;
  place->start = start;
  return clip->id;
}

}  // namespace

void Take::Hear(const engine::Engine::Heard& heard, const std::optional<engine::Loop>& loop) {
  const auto& message = heard.message;
  if (!message.isNoteOnOrOff()) return;
  const int key = message.getNoteNumber();
  LetGo(heard.track, key, heard.tick, heard.pass, loop);
  if (message.isNoteOn())
    held_[{heard.track, key}] = {std::llround(heard.tick), heard.pass, message.getVelocity(), loop};
}

void Take::End(double tick, int pass, const std::optional<engine::Loop>& loop,
               std::optional<int> track) {
  for (const auto& [where, held] : std::map(held_))
    if (!track || where.first == *track) LetGo(where.first, where.second, tick, pass, loop);
}

void Take::LetGo(int track, int key, double tick, int pass,
                 const std::optional<engine::Loop>& loop) {
  const auto found = held_.find({track, key});
  if (found == held_.end()) return;
  auto [start, began, velocity, round] = found->second;
  held_.erase(found);
  if (!round) round = loop;
  Tick end = std::llround(tick);
  if (round && pass > began && start <= round->end) {
    end = round->end;
    start = std::min(start, end - 1);  // As it may have been rounded to there.
  } else if (pass < began) {           // `tick` is from before it.
    end = start;
  }
  ended_[track].push_back(
      {start, std::max(end - start, Tick{1}), static_cast<std::uint8_t>(key), velocity});
}

std::function<void(project::Project&)> Take::Write(std::function<int()> new_id) {
  if (ended_.empty()) return {};
  return [ended = std::exchange(ended_, {}), clips = clips_,
          new_id = std::move(new_id)](project::Project& song) {
    const engine::MeterMap meters(song.meters);
    for (const auto& [id, notes] : ended)
      if (auto* const track = project::Find(song, id))
        (*clips)[id] = Add(*track, (*clips)[id], notes, meters, new_id);
  };
}

}  // namespace studio
