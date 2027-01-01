#ifndef DOMAINS_MEDIA_APPS_STUDIO_TARGET_H
#define DOMAINS_MEDIA_APPS_STUDIO_TARGET_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <string>
#include <vector>

#include "domains/media/apps/studio/session.h"
#include "domains/media/libs/engine/curve.h"
#include "domains/media/libs/project/project.h"

namespace studio {

juce::String VolumeText(double decibels);
juce::String PanText(double pan);

// What a curve moves: the volume or the pan of a track or engine::kMix, a parameter of a plug-in on
// it, or the level of what it sends.
struct Target {
  // Nothing is what the lane of a track that isn't heard shows until a knob is chosen.
  enum class Kind { kVolume, kPan, kParameter, kSend, kNothing };
  Kind kind = Kind::kVolume;
  int plugin = 0;              // As project::PluginOf has it.
  std::string parameter = {};  // By its ID.
  int bus = 0;                 // That a send goes to.

  bool operator==(const Target&) const = default;
};
// The one that the song has for it, which is empty if there is none.
const engine::Curve& CurveOf(const project::Project& song, int track, const Target& target);
// Without a curve nothing else moves a parameter either.
void SetCurve(project::Project& song, int track, const Target& target, engine::Curve curve);
// Its name, and that of the plug-in that has it, if one does.
struct Name {
  juce::String name, plugin;
  bool operator==(const Name&) const = default;
};
Name NameOf(const Session& session, const Target& target);
// What the plug-in lets others move, if it is loaded.
const std::vector<engine::Parameter>& OfferedBy(const Session& session, int plugin);

// How far a full output moves it, such as "+12.0 dB".
juce::String DepthText(Target::Kind kind, float depth);
// Those that move it.
std::vector<engine::Signal> SignalsTo(const project::Project& song, int track,
                                      const Target& target);
// The same in words, or nothing.
juce::String MovedBy(const Session& session, int track, const Target& target);
// Has the output `channel` of the track `from` move it as far as `depth`, or no longer if that is
// 0. A parameter without a curve gets one that stays where its knob is. An edit.
void SetMovedBy(Session& session, int track, const Target& target, int from, int channel,
                float depth);
// Chooses that. `session` must outlive it, here and below.
// The channels of a plug-in as the menu has them. The first `main` are what it sounds like, if
// anything, so those of its own for this come first.
std::vector<int> OutputsInOrder(int channels, int main);
juce::PopupMenu MovedByMenu(Session& session, int track, const Target& target);

// Something that an output of a track moves.
struct Moved {
  int track;  // That it is on.
  Target target;
  int channel;
  float depth;
  bool operator==(const Moved&) const = default;
};
// An output of the plug-in of `track`, by its name or its number.
juce::String OutputOf(const Session& session, int track, int channel);
std::vector<Moved> MovedFrom(const project::Project& song, int track);
// Chooses how far, or no longer.
juce::PopupMenu DepthMenu(Session& session, int from, const Moved& moved);

}  // namespace studio

#endif
