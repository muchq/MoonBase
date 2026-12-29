#ifndef DOMAINS_MEDIA_APPS_SQUISH_POSTER_H
#define DOMAINS_MEDIA_APPS_SQUISH_POSTER_H

#include "domains/media/libs/audio/ui/poster.h"
#include "domains/media/libs/audio/ui/space.h"

namespace squish {

// A moon in a ring that pulls tight when it is clicked, and lets it spring back. `space` must
// outlive it.
audio::Poster AboutPoster(const audio::Space& space);

}  // namespace squish

#endif
