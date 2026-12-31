#include "domains/media/apps/studio/part.h"

#include <algorithm>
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

  const auto digits = juce::String(song.tracks.size()).length();
  const engine::TempoMap tempo(song.tempo);
  // What there is of the effects that are on, or nothing if one is off, which is `stops`.
  const auto chain = [&](const std::vector<project::Effect>& effects, bool heard,
                         std::optional<int>& stops) {
    std::vector<engine::Job::Effect> all;
    std::vector<int> loading, missing;
    for (const auto& effect : effects) {
      if (!effect.on) continue;
      const auto found = look(effect.id, effect.plugin);
      if (found.off) return stops = effect.id, std::vector<engine::Job::Effect>();
      if (found.plugin)
        all.push_back({*found.plugin, *effect.plugin.settings});
      else
        (found.loading ? loading : missing).push_back(effect.id);
    }
    if (heard) {
      order.loading.insert(order.loading.end(), loading.begin(), loading.end());
      order.missing.insert(order.missing.end(), missing.begin(), missing.end());
    }
    return all;
  };
  int number = 0;
  for (const auto& track : song.tracks) {
    ++number;
    const auto own = [&] {
      const auto name =
          juce::String(number).paddedLeft('0', digits) + " " + track.instrument->name + ".wav";
      return where.getChildFile(juce::File::createLegalFileName(name));
    };
    if (track.mix.mute) {
      if (part == Part::kEachTrack && track.instrument) job.gone.push_back(own());
      continue;
    }
    auto notes = project::NotesOf(track);
    const bool has_any = engine::AnySound(notes, tempo, rate, range);
    const auto found = track.instrument ? look(track.id, *track.instrument) : Found();
    if (!found.plugin) {
      if (has_any) (found.loading ? order.loading : order.silent).push_back(track.id);
      continue;
    }
    std::optional<int> stops;
    auto effects = chain(track.effects, has_any, stops);
    if (stops) {
      if (has_any) order.silent.push_back(track.id);
      continue;
    }
    job.tracks.push_back({*found.plugin, *track.instrument->settings, std::move(notes), track.mix,
                          std::move(effects)});
    if (part == Part::kEachTrack)
      job.outputs.push_back({own(), static_cast<int>(job.tracks.size())});
  }
  if (part == Part::kEachTrack) return order;
  job.effects = chain(song.effects, true, order.stops);
  if (!job.tracks.empty() && !order.stops) job.outputs.push_back({where});
  return order;
}

bool AllMuted(const project::Project& song) {
  return !song.tracks.empty() &&
         std::ranges::all_of(song.tracks, [](const auto& track) { return track.mix.mute; });
}

juce::String TooLoud(float peak) {
  const auto over = juce::Decibels::gainToDecibels(peak);
  return over < 0.1f ? juce::String() : juce::String(over, 1) + " dB too loud";
}

}  // namespace studio
