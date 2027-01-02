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

// What there is of a plug-in of the song.
struct Found {
  std::optional<juce::PluginDescription> plugin = {};  // If it can play.
  bool loading = false;                                // Or not yet.
  bool off = false;                                    // Or not again, as it crashed.
};
// By the ID that project::ForEachPlugin has for it.
using Look = std::function<Found(int id, const project::Plugin&)>;

struct Order {
  engine::Job job;  // Without outputs if nothing plays.
  // The tracks, by ID, that should be in it, but that can't play, or not yet. An effect that is off
  // silences its track.
  std::vector<int> silent, loading;
  // Effects that would be heard, by ID, but aren't here, so that the sound goes past them.
  std::vector<int> missing = {};
  std::optional<int> stops = {};  // The one on the mix that is off, and so silences it all.
};
// To the file `where`, or in that folder for each track. With the settings that `song` has, and the
// sound files that are in `folder`.
Order Place(const project::Project& song, const juce::File& folder, const Look& look, double rate,
            Part part, const juce::File& where, engine::Loop selection = {});

// The same for one track, or only the clip that it has at `clip`, as it is before its volume, pan
// and sends, and until that has rung out. The file of a track is as long as the song, as a track
// can be heard after its last clip. That of a clip begins with it, and is over once it is.
Order PlaceBounce(const project::Project& song, const juce::File& folder, const Look& look,
                  double rate, int track, const std::optional<project::Place>& clip,
                  const juce::File& where);

// Takes out the sounds that are over before the part begins or begin after it, unless
// it rings on, and those whose
// files can't be read, which it names.
juce::StringArray DropLost(engine::Job& job);

// Whether no track gets to the mix, which leaves nothing to export of it.
bool AllMuted(const project::Project& song);

// How far a peak is above what most players can play without distorting it, or nothing.
juce::String TooLoud(float peak);

}  // namespace studio

#endif
