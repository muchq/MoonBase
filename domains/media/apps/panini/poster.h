#ifndef DOMAINS_MEDIA_APPS_PANINI_POSTER_H
#define DOMAINS_MEDIA_APPS_PANINI_POSTER_H

#include "domains/media/libs/audio/ui/controls.h"
#include "domains/media/libs/audio/ui/poster.h"

namespace panini {

// Two halves, with a curve between.
audio::Sketch Mark();
// The same, with a layer for each band. A click presses it.
audio::Poster AboutPoster();

}  // namespace panini

#endif
