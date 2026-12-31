#ifndef DOMAINS_MEDIA_APPS_STUDIO_PART_H
#define DOMAINS_MEDIA_APPS_STUDIO_PART_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <optional>
#include <vector>

#include "domains/media/libs/engine/job.h"
#include "domains/media/libs/project/project.h"

namespace studio {

// What to export: the song until it has rung out, its loop or what the player selected of it
// exactly as long as that is, or the song with a file for each track that adds to it.
enum class Part { kSong, kLoop, kSelection, kEachTrack };

// If there is any of it. `selection` is for that part only, here and below.
bool Has(const project::Project& song, Part part, engine::Loop selection = {});

// What a track would play with.
struct Found {
  std::optional<juce::PluginDescription> plugin = {};  // If it can.
  bool loading = false;                                // Or not yet.
};
using Look = std::function<Found(const project::Track&)>;

struct Order {
  engine::Job job;  // Without outputs if nothing plays.
  // The tracks, by ID, that should be in it, but that can't play, or not yet.
  std::vector<int> silent, loading;
};
// To the file `where`, or in that folder for each track. With the settings that `song` has.
Order Place(const project::Project& song, const Look& look, double rate, Part part,
            const juce::File& where, engine::Loop selection = {});

// Which leaves nothing to export.
bool AllMuted(const project::Project& song);

// How far a peak is above what most players can play without distorting it, or nothing.
juce::String TooLoud(float peak);

}  // namespace studio

#endif
