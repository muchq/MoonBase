#include "domains/media/apps/studio/part.h"

#include <utility>

#include "domains/media/libs/engine/sequencer.h"

namespace studio {
namespace {

engine::Loop RangeOf(const project::Project& song, Part part, engine::Loop selection) {
  if (part == Part::kLoop) return project::LoopOf(song).value_or(engine::Loop());
  if (part == Part::kSelection) return selection;
  return {0, project::EndOf(song)};
}

}  // namespace

bool Has(const project::Project& song, Part part, engine::Loop selection) {
  const auto range = RangeOf(song, part, selection);
  return range.end > range.start;
}

Order Place(const project::Project& song, const Look& look, double rate, Part part,
            const juce::File& where, engine::Loop selection) {
  const auto range = RangeOf(song, part, selection);
  Order order;
  auto& job = order.job;
  job.timeline = {.tempo = song.tempo, .meters = song.meters};
  job.from = range.start;
  job.to = range.end;
  job.rings = part == Part::kSong || part == Part::kEachTrack;
  job.rate = rate;
  if (part != Part::kEachTrack) job.outputs.push_back({where, {}});

  const auto digits = juce::String(song.tracks.size()).length();
  const engine::TempoMap tempo(song.tempo);
  int number = 0;
  for (const auto& track : song.tracks) {
    ++number;
    auto notes = project::NotesOf(track);
    const bool has_any = engine::AnySound(notes, tempo, rate, range);
    const auto found = track.instrument ? look(track) : Found();
    if (!found.plugin) {
      if (has_any) (found.loading ? order.loading : order.silent).push_back(track.id);
      continue;
    }
    if (part == Part::kEachTrack) {
      if (!has_any) continue;
      const auto name =
          juce::String(number).paddedLeft('0', digits) + " " + track.instrument->name + ".wav";
      job.outputs.push_back({where.getChildFile(juce::File::createLegalFileName(name)), {}});
    }
    job.outputs.back().tracks.push_back(
        {*found.plugin, *track.instrument->settings, std::move(notes)});
  }
  if (!job.outputs.empty() && job.outputs[0].tracks.empty()) job.outputs.clear();
  return order;
}

juce::String TooLoud(float peak) {
  const auto over = juce::Decibels::gainToDecibels(peak);
  return over < 0.1f ? juce::String() : juce::String(over, 1) + " dB too loud";
}

}  // namespace studio
