#ifndef DOMAINS_MEDIA_APPS_HOPSCOTCH_POSTER_H
#define DOMAINS_MEDIA_APPS_HOPSCOTCH_POSTER_H

#include "domains/media/libs/audio/ui/poster.h"

namespace hopscotch {

// A stone hops up a chalk court, and each square stays lit for a while after it. A click
// drops a ring where the stone is, which comes back fainter and fainter.
audio::Poster AboutPoster();

}  // namespace hopscotch

#endif
