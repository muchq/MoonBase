#ifndef DOMAINS_MEDIA_APPS_STUDIO_ROUTES_H
#define DOMAINS_MEDIA_APPS_STUDIO_ROUTES_H

#include <juce_gui_basics/juce_gui_basics.h>

#include "domains/media/apps/studio/session.h"

namespace studio {

// Where the chosen track goes, or how much it moves, in a few words, or nothing if there is none.
juce::String RoutesOf(const Session& session);
// Chooses that, and what it sends to buses besides. Of one that moves others, how far and whose
// notes it has. `session` must outlive it.
juce::PopupMenu RoutesMenu(Session& session);

}  // namespace studio

#endif
