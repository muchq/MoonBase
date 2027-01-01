#ifndef DOMAINS_MEDIA_APPS_STUDIO_ROUTES_H
#define DOMAINS_MEDIA_APPS_STUDIO_ROUTES_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

#include "domains/media/apps/studio/session.h"

// The menus of a track, and where it goes. `session` must outlive each.
namespace studio {

// Where a track goes: the main track, a bus or a new one.
juce::String OutputOf(const Session& session, int track);
juce::PopupMenu OutputMenu(Session& session, int track);

// Of what it sends to a bus.
juce::PopupMenu SendMenu(Session& session, int track, int bus);

// How much one that moves others does, in a few words. Or nothing, if it is another.
juce::String TargetsOf(const Session& session, int track);
// How far it moves each, and whose notes it has.
juce::PopupMenu TargetsMenu(Session& session, int track);

// Puts each kind of track that can be added in a menu.
void AddTracks(juce::PopupMenu& menu, Session& session);
// What a right-click on a track opens, or on engine::kMix. `rename` opens its name to type another.
juce::PopupMenu TrackMenu(Session& session, int track, std::function<void()> rename);

}  // namespace studio

#endif
