#include "domains/media/apps/studio/part.h"

#include <algorithm>
#include <utility>

#include "domains/media/libs/project/project.h"

namespace studio {
namespace {

engine::Loop RangeOf(const project::Project& song, Part part, engine::Loop selection) {
  if (part == Part::kLoop) return project::LoopOf(song).value_or(engine::Loop());
  if (part == Part::kSelection) return selection;
  return {0, project::EndOf(song)};
}

}  // namespace

bool Has(const Session& session, Part part, engine::Loop selection) {
  const auto range = RangeOf(session.song(), part, selection);
  return range.end > range.start;
}

Order Place(Session& session, Part part, const juce::File& where, engine::Loop selection) {
  const auto& song = session.song();
  const auto [from, to] = RangeOf(song, part, selection);
  Order order;
  auto& job = order.job;
  job.timeline = {.tempo = song.tempo, .meters = song.meters};
  job.from = from;
  job.to = to;
  job.rings = part == Part::kSong || part == Part::kEachTrack;
  if (const double rate = session.engine().devices().rate; rate > 0) job.rate = rate;
  if (part != Part::kEachTrack) job.outputs.push_back({where, {}});

  const auto digits = juce::String(song.tracks.size()).length();
  int number = 0;
  for (const auto& track : song.tracks) {
    ++number;
    auto notes = project::NotesOf(track);
    const bool has_any = std::ranges::any_of(notes, [&](const auto& note) {
      return note.start < to && (note.start >= from || note.start + note.length > from);
    });
    const auto loaded = session.engine().tracks().find(track.id);
    using State = engine::Engine::State;
    const auto state = loaded == session.engine().tracks().end() || !track.instrument
                           ? State::kFailed
                           : loaded->second.state;
    if (state != State::kPlaying) {
      if (has_any) (state == State::kLoading ? order.loading : order.silent).add(track.name);
      continue;
    }
    if (part == Part::kEachTrack) {
      if (!has_any) continue;
      const auto name =
          juce::String(number).paddedLeft('0', digits) + " " + track.instrument->name + ".wav";
      job.outputs.push_back({where.getChildFile(juce::File::createLegalFileName(name)), {}});
    }
    job.outputs.back().tracks.push_back(
        {loaded->second.plugin, *track.instrument->settings, std::move(notes)});
  }
  if (!job.outputs.empty() && job.outputs[0].tracks.empty()) job.outputs.clear();
  return order;
}

}  // namespace studio
