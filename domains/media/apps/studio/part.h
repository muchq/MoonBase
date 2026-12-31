#ifndef DOMAINS_MEDIA_APPS_STUDIO_PART_H
#define DOMAINS_MEDIA_APPS_STUDIO_PART_H

#include <juce_core/juce_core.h>

#include "domains/media/apps/studio/session.h"
#include "domains/media/libs/engine/job.h"

namespace studio {

// What to export: the song until it has rung out, its loop or what the player selected of it
// exactly as long as that is, or the song with a file for each track.
enum class Part { kSong, kLoop, kSelection, kEachTrack };

// If there is any of it. `selection` is for that part only, here and below.
bool Has(const Session& session, Part part, engine::Loop selection = {});

struct Order {
  engine::Job job;  // Without outputs if nothing plays.
  // The tracks that should be in it, but whose instrument doesn't play, or not yet.
  juce::StringArray silent, loading;
};
// To the file `where`, or in that folder for each track.
Order Place(Session& session, Part part, const juce::File& where, engine::Loop selection = {});

}  // namespace studio

#endif
