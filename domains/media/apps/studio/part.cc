#include "domains/media/apps/studio/part.h"

#include <algorithm>
#include <map>
#include <set>
#include <utility>

#include "domains/media/libs/engine/sequencer.h"
#include "domains/media/libs/engine/sound_file.h"

namespace studio {
namespace {

engine::Loop RangeOf(const project::Project& song, Part part, engine::Loop selection) {
  if (part == Part::kLoop) return project::LoopOf(song).value_or(engine::Loop());
  if (part == Part::kSelection) return selection;
  return {0, project::EndOf(song)};
}

// In the folder of the bus that it goes to, if it goes to one.
juce::File FileOf(const project::Project& song, const project::Track& track,
                  const juce::File& folder) {
  const auto name_of = [&](const project::Track& each) {
    const auto digits = juce::String(song.tracks.size()).length();
    return juce::File::createLegalFileName(
        juce::String(&each - song.tracks.data() + 1).paddedLeft('0', digits) + " " +
        (each.instrument ? each.instrument->name : each.name));
  };
  auto path = name_of(track) + ".wav";
  for (const auto* bus = project::Find(song, track.out); bus; bus = project::Find(song, bus->out))
    path = name_of(*bus) + "/" + path;
  return folder.getChildFile(path);
}

// The tracks that aren't muted, those that a sidechain on one of these or on the mix hears, and
// those that move any of them.
std::set<int> Heard(const project::Project& song, Part part) {
  std::set<int> heard;
  std::vector<int> next;
  const auto moved_by = [&](const std::vector<engine::Signal>& signals) {
    for (const auto& signal : signals) next.push_back(signal.from);
  };
  const auto listen = [&](const std::vector<project::Effect>& effects) {
    for (const auto& effect : effects)
      if (effect.on) {
        if (effect.hears != 0) next.push_back(effect.hears);
        moved_by(effect.plugin.signals);
      }
  };
  for (const auto& track : song.tracks)
    if (!track.mix.mute && !track.mover) next.push_back(track.id);
  if (part != Part::kEachTrack) {
    listen(song.effects);
    moved_by(song.curves.signals);
  }
  while (!next.empty()) {
    const int id = next.back();
    next.pop_back();
    if (!heard.insert(id).second) continue;
    const auto& track = *project::Find(song, id);
    listen(track.effects);
    moved_by(project::CurvesOf(track).signals);
  }
  return heard;
}

}  // namespace

bool Has(const project::Project& song, Part part, engine::Loop selection) {
  const auto range = RangeOf(song, part, selection);
  return range.end > range.start;
}

Order Place(const project::Project& song, const juce::File& folder, const Look& look, double rate,
            Part part, const juce::File& where, engine::Loop selection) {
  const auto range = RangeOf(song, part, selection);
  Order order;
  auto& job = order.job;
  job.timeline = {.tempo = song.tempo, .meters = song.meters};
  job.from = range.start;
  job.to = range.end;
  job.rings = part == Part::kSong || part == Part::kEachTrack;
  job.rate = rate;

  const engine::TempoMap tempo(song.tempo);
  const auto heard = Heard(song, part);
  std::set<int> eared;  // What a sidechain hears.
  const auto hear = [&](const std::vector<project::Effect>& effects) {
    for (const auto& effect : effects)
      if (effect.on && effect.hears != 0) eared.insert(effect.hears);
  };
  hear(song.effects);
  for (const auto& track : song.tracks) hear(track.effects);
  std::map<int, int> numbers;  // Of the tracks in the job, by ID.
  // What there is of the effects that are on, or nothing if one is off, which is `stops`.
  const auto chain = [&](const std::vector<project::Effect>& effects, std::optional<int>& stops) {
    for (const auto& effect : effects)
      if (effect.on && look(effect.id, effect.plugin).off)
        return stops = effect.id, std::vector<engine::Job::Effect>();
    std::vector<engine::Job::Effect> all;
    for (const auto& effect : effects) {
      if (!effect.on) continue;
      const auto found = look(effect.id, effect.plugin);
      if (found.plugin)
        all.push_back({*found.plugin, *effect.plugin.settings, effect.hears,
                       project::CurvesOf(effect.plugin)});
      else
        (found.loading ? order.loading : order.missing).push_back(effect.id);
    }
    return all;
  };
  const auto has_any = [&](const project::Track& track) {
    if (!heard.contains(track.id)) return false;
    if (track.audio)
      return std::ranges::any_of(track.places, [&](const auto& place) {
        return place.start < range.end && place.start + place.length > range.start;
      });
    return track.mover || engine::AnySound(project::NotesOf(track), tempo, rate, range);
  };
  bool any = false;  // That is heard by itself.
  for (const auto& track : song.tracks) {
    const auto file = FileOf(song, track, where);
    // Where it was before it went to a bus, it would be in the mix twice.
    const auto lose_old = [&] {
      if (track.out != 0) job.gone.push_back(where.getChildFile(file.getFileName()));
    };
    const bool no_file = track.mix.mute || track.mover;
    if (no_file && part == Part::kEachTrack && (track.instrument || track.bus || track.audio)) {
      job.gone.push_back(file);
      lose_old();
    }
    if (!track.bus && !heard.contains(track.id)) continue;
    std::optional<int> stops;
    if (track.bus) {
      auto& bus = job.buses.emplace_back(track.mix);
      bus.curves = project::CurvesOf(track);
      if (heard.contains(track.id)) bus.effects = chain(track.effects, stops);
      numbers[track.id] = -static_cast<int>(job.buses.size());
      // It is still there, or what goes to it would go past it.
      if (stops) {
        bus.mix.mute = true;
        if (std::ranges::any_of(song.tracks, [&](const auto& each) {
              return has_any(each) && project::Reaches(song, each.id, track.id, false);
            }))
          order.silent.push_back(track.id);
      }
    } else if (track.audio) {
      auto effects = chain(track.effects, stops);
      if (stops) {
        if (has_any(track)) order.silent.push_back(track.id);
        continue;
      }
      any = true;
      job.buses.push_back({.mix = track.mix,
                           .effects = std::move(effects),
                           .curves = project::CurvesOf(track),
                           .sounds = project::SoundsOf(track, folder)});
      numbers[track.id] = -static_cast<int>(job.buses.size());
    } else {
      const auto found = track.instrument ? look(track.id, *track.instrument) : Found();
      if (!found.plugin) {
        if (has_any(track)) (found.loading ? order.loading : order.silent).push_back(track.id);
        continue;
      }
      // What moves others comes before its effects, which are only for a sidechain.
      auto effects = !track.mover || eared.contains(track.id) ? chain(track.effects, stops)
                                                              : std::vector<engine::Job::Effect>();
      if (stops) {
        if (has_any(track)) order.silent.push_back(track.id);
        if (!track.mover) continue;
        eared.erase(track.id);
      }
      job.tracks.push_back({*found.plugin, *track.instrument->settings,
                            project::NotesOf(song, track), track.mix, std::move(effects)});
      job.tracks.back().curves = project::CurvesOf(track);
      job.tracks.back().signals = track.mover;
      any |= !track.mover;
      numbers[track.id] = static_cast<int>(job.tracks.size());
    }
    if (part == Part::kEachTrack && !no_file && !stops) {
      job.outputs.push_back({file, numbers[track.id]});
      lose_old();
    }
  }
  // Of the buses, only those that something plays into.
  for (const auto& bus : song.tracks) {
    if (part != Part::kEachTrack || !bus.bus || bus.mix.mute) continue;
    std::vector<int> into;
    for (const auto& track : song.tracks)
      if (!track.bus && !track.mix.mute && project::Reaches(song, track.id, bus.id, false))
        into.push_back(track.id);
    if (std::ranges::any_of(into, [&](int id) { return numbers.contains(id); })) continue;
    std::erase_if(job.outputs, [&](const auto& each) { return each.track == numbers[bus.id]; });
    if (into.empty()) job.gone.push_back(FileOf(song, bus, where));
  }
  if (part != Part::kEachTrack) {
    job.effects = chain(song.effects, order.stops);
    job.mix = song.mix;
    job.curves = project::CurvesOf(song.curves);
    if (any && !order.stops && !AllMuted(song)) job.outputs.push_back({where});
  }

  // By the numbers that they have there.
  const auto number = [&](int id) {
    const auto found = numbers.find(id);
    return found == numbers.end() ? 0 : found->second;
  };
  // Without those from tracks that can't play.
  const auto moved_by = [&](engine::Curves& curves) {
    for (auto& signal : curves.signals) signal.from = number(signal.from);
    std::erase_if(curves.signals, [](const auto& signal) { return signal.from == 0; });
  };
  const auto listen = [&](std::vector<engine::Job::Effect>& effects) {
    for (auto& effect : effects) {
      moved_by(effect.curves);
      if (effect.hears == 0) continue;
      effect.hears = eared.contains(effect.hears) ? number(effect.hears) : 0;
      // One that nothing has, for silence. With none it would hear itself.
      if (effect.hears == 0) effect.hears = -static_cast<int>(job.buses.size()) - 1;
    }
  };
  listen(job.effects);
  moved_by(job.curves);
  for (const auto& track : song.tracks) {
    const int own = number(track.id);
    const auto go = [&](auto& to) {
      listen(to.effects);
      moved_by(to.curves);
      if (track.out != 0) to.out.to = number(track.out);
      for (const auto& send : track.sends)
        to.sends.push_back({number(send.to), project::GainOf(send), send.curve});
    };
    if (own > 0) go(job.tracks[static_cast<size_t>(own) - 1]);
    if (own < 0) go(job.buses[static_cast<size_t>(-own) - 1]);
  }
  return order;
}

Order PlaceBounce(const project::Project& song, const juce::File& folder, const Look& look,
                  double rate, int id, const std::optional<project::Place>& clip,
                  const juce::File& where) {
  auto alone = song;
  for (auto& track : alone.tracks) track.mix.mute |= !project::Reaches(song, track.id, id);
  auto& track = *project::Find(alone, id);
  track.mix = {};
  track.curves = {};
  track.out = 0;
  track.sends.clear();
  if (clip) track.places = {*clip};
  auto order = Place(alone, folder, look, rate, Part::kEachTrack, where);
  auto& job = order.job;
  const auto file = FileOf(alone, track, where);
  std::erase_if(job.outputs, [&](const auto& output) { return output.file != file; });
  for (auto& output : job.outputs) output.file = where;
  job.gone.clear();
  job.to = 0;
  for (const auto& place : track.places) job.to = std::max(job.to, place.start + place.length);
  if (clip) job.from = clip->start;
  return order;
}

juce::StringArray DropLost(engine::Job& job) {
  std::map<juce::File, bool> reads;
  juce::StringArray lost;
  for (auto& bus : job.buses)
    std::erase_if(bus.sounds, [&](const engine::Sound& sound) {
      if ((sound.at >= job.to && !job.rings) || sound.at + sound.length <= job.from) return true;
      const auto [file, first] = reads.try_emplace(sound.file);
      juce::String why;
      if (first) file->second = engine::OpenSound(sound.file, why) != nullptr;
      if (!file->second) lost.addIfNotAlreadyThere(sound.file.getFileName());
      return !file->second;
    });
  return lost;
}

bool AllMuted(const project::Project& song) {
  return std::ranges::any_of(song.tracks, [](const auto& track) { return !track.bus; }) &&
         std::ranges::none_of(song.tracks, [&](const auto& track) {
           return !track.bus && project::IsHeard(song, track.id);
         });
}

juce::String TooLoud(float peak) {
  const auto over = juce::Decibels::gainToDecibels(peak);
  return over < 0.1f ? juce::String() : juce::String(over, 1) + " dB over full scale";
}

}  // namespace studio
