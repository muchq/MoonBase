#ifndef DOMAINS_MEDIA_LIBS_PROJECT_PROJECT_H
#define DOMAINS_MEDIA_LIBS_PROJECT_PROJECT_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <cstdint>
#include <functional>
#include <optional>
#include <set>
#include <vector>

#include "domains/media/libs/engine/chain.h"
#include "domains/media/libs/engine/curve.h"
#include "domains/media/libs/engine/mix.h"
#include "domains/media/libs/engine/sound.h"
#include "domains/media/libs/engine/timeline.h"
#include "domains/media/libs/project/shared.h"

namespace project {

// A plug-in as a project knows it: what identifies it on any computer, never where it is, and
// its settings. Holding one doesn't need the plug-in to be here.
struct Plugin {
  juce::String format, name, manufacturer;
  int id = 0;
  Settings settings;
  engine::ParameterCurves curves = {};  // None of them is empty.
  // From movers, by their IDs, to parameters that have a curve.
  std::vector<engine::Signal> signals = {};

  // Whatever their settings, and what moves them.
  bool SameAs(const Plugin& other) const {
    return format == other.format && name == other.name && manufacturer == other.manufacturer &&
           id == other.id;
  }
  bool operator==(const Plugin&) const = default;
};

// A controller, pitch bend, or the pressure on all of the keys.
struct Control {
  static constexpr int kBend = 128, kPressure = 129;

  engine::Tick at = 0;
  int what = 0;  // A MIDI controller up to 127, or one of those.
  int value = 0;

  bool operator==(const Control&) const = default;
};

// A sound file that the song keeps a copy of.
struct Audio {
  juce::String file;     // Its name there, as KeepSound says.
  double seconds = 0.0;  // How long it is.

  bool operator==(const Audio&) const = default;
};

// A part of a track. What is in it counts from its start.
struct Clip {
  int id = 0;  // From 1. It never changes, and no other clip of its track has it.
  juce::String name;
  engine::Tick length = 0;
  Shared<std::vector<engine::Note>> notes = {};
  Shared<std::vector<Control>> controls = {};  // Kept, but nothing plays them yet.
  // In place of all that, on an audio track. Then the length says nothing, as this has its own.
  std::optional<Audio> audio = {};

  bool operator==(const Clip&) const = default;
};

// Where a clip is on the timeline. It can be in several places, or in none.
struct Place {
  int clip = 0;  // By ID.
  engine::Tick start = 0;
  engine::Tick length = 0;  // Longer than the clip repeats it.
  engine::Tick offset = 0;  // How far into the clip it begins.
  // For audio, in place of that, as it is as fast whatever the tempo: how far in, in seconds, and
  // whether it goes round once it is over.
  double from = 0.0;
  bool repeats = false;
  bool cut = false;  // Ends before or after its file does, and stays that long.

  bool operator==(const Place&) const = default;
};

struct Effect {
  int id = 0;  // From 1. It never changes, and no other effect or track has it.
  Plugin plugin;
  bool on = true;  // Or the sound goes past it.
  int hears = 0;   // The track whose sound its sidechain has, or 0 for none.

  bool operator==(const Effect&) const = default;
};

// Some of a track's sound, that goes to a bus besides where all of it goes.
struct Send {
  int to = 0;                // By ID.
  double level = 0.0;        // In decibels, as a volume is.
  engine::Curve curve = {};  // Of the level, which it takes the place of if there is one.

  bool operator==(const Send&) const = default;
};

// How a track's own part of the mix changes along the song, or all of it.
struct MixCurves {
  engine::Curve volume, pan;
  std::vector<engine::Signal> signals = {};  // From movers, by their IDs, to either.

  bool operator==(const MixCurves&) const = default;
};

// Or a bus, which has the sound that others send it in place of an instrument and clips.
struct Track {
  juce::String name;
  std::optional<Plugin> instrument;
  int id = 1;  // From 1. It never changes, and no other track or effect has it.
  std::vector<Clip> clips = {};
  std::vector<Place> places = {};
  engine::Mix mix = {};
  std::vector<Effect> effects = {};  // In order, before the mix.
  bool bus = false;
  int out = 0;                   // The bus that it goes to, by ID, or 0 for the mix.
  std::vector<Send> sends = {};  // Each to another bus.
  MixCurves curves = {};
  // Its instrument isn't heard, and goes nowhere, but others have signals from it.
  bool mover = false;
  std::vector<int> follows = {};  // The tracks whose notes a mover plays too, by ID.
  bool audio = false;             // Its clips are sound files, so it has no instrument.

  bool operator==(const Track&) const = default;
};

struct Project {
  std::vector<Track> tracks;
  std::vector<engine::Tempo> tempo = {};   // 120 if there is none.
  std::vector<engine::Meter> meters = {};  // 4/4 if there is none.
  std::optional<engine::Loop> loop = {};
  bool loops = true;  // Or the loop is off, and only kept.
  // Of all of the tracks together. The mix is after the effects, and never muted.
  std::vector<Effect> effects = {};
  engine::Mix mix = {};
  MixCurves curves = {};

  bool operator==(const Project&) const = default;
};

// The loop that it plays, unless that is off.
inline std::optional<engine::Loop> LoopOf(const Project& project) {
  return project.loops ? project.loop : std::nullopt;
}

// Nothing in a song is later than this, which is days.
inline constexpr engine::Tick kLongest = engine::Tick{1} << 30;
inline constexpr engine::Tick kShortestClip = engine::kTicksPerBeat / 8;
inline constexpr int kMostNotes = 1'000'000;  // That a song plays, each repeat's too.
inline constexpr int kHighestId = 1 << 30;
// Whether it could be opened again once it is saved, and if not, why.
juce::Result Check(const Project& project);
inline bool Valid(const Project& project) { return Check(project).wasOk(); }

const Track* Find(const Project& project, int track);
Track* Find(Project& project, int track);

// What a send is multiplied by, besides its curve.
inline float GainOf(const Send& send) {
  return send.curve.empty() ? engine::Mix{.volume = send.level}.Gains()[0] : 1.0f;
}

// With all that others sent it or heard of it.
void Remove(Project& project, int track);

// Those that the sound of these gets to, themselves among them. With `ears`, by a sidechain too.
std::set<int> ReachedFrom(const Project& project, std::set<int> from, bool ears = true);
inline bool Reaches(const Project& project, int from, int to, bool ears = true) {
  return ReachedFrom(project, {from}, ears).contains(to);
}

// Whether its sound gets to the mix, only by tracks that aren't muted and by the routes that pass.
bool IsHeard(
    const Project& project, int track,
    const std::function<bool(int from, int to)>& passes = [](int, int) { return true; });

// The effects of a track, or of all of them together for engine::kMix, if there is such a track.
const std::vector<Effect>* EffectsOf(const Project& project, int track);
std::vector<Effect>* EffectsOf(Project& project, int track);
// And how it is mixed.
const engine::Mix* MixOf(const Project& project, int track);
engine::Mix* MixOf(Project& project, int track);
const MixCurves* MixCurvesOf(const Project& project, int track);
MixCurves* MixCurvesOf(Project& project, int track);
const Send* SendOf(const Project& project, int track, int to);
Send* SendOf(Project& project, int track, int to);

// Calls `with` with each plug-in, and the ID that it goes by: its effect's, or its track's if it is
// the instrument. First come those that the rest go through.
template <typename AProject, typename With>
void ForEachPlugin(AProject& project, With with) {
  const auto each = [&](auto& effects) {
    for (auto& effect : effects) with(effect.id, effect.plugin);
  };
  each(project.effects);
  for (auto& track : project.tracks) {
    each(track.effects);
    if (track.instrument) with(track.id, *track.instrument);
  }
}
const Plugin* PluginOf(const Project& project, int id);
Plugin* PluginOf(Project& project, int id);

engine::Curves CurvesOf(const MixCurves& curves);
// With those of its instrument.
engine::Curves CurvesOf(const Track& track);
engine::Curves CurvesOf(const Plugin& plugin);

// Whether the two are of one output to one thing.
inline bool SameWay(const engine::Signal& a, const engine::Signal& b) {
  return a.from == b.from && a.channel == b.channel && a.to == b.to && a.parameter == b.parameter;
}
// In place of the one that goes the same way, if there is one. A depth of 0 is none at all. A
// parameter whose last one goes has no curve either, if that was only the one point.
void SetSignal(MixCurves& curves, const engine::Signal& signal);
void SetSignal(Plugin& plugin, const engine::Signal& signal);
// Takes back all that it moves, or with `mover` makes it one, whose sound goes nowhere.
void SetMover(Project& project, int track, bool mover);

// All that `track`, a valid one, plays, from the start of the song. A note ends with its clip and
// with its place, and one that began before its place isn't played.
std::vector<engine::Note> NotesOf(const Track& track);
// With those of the tracks that it follows.
std::vector<engine::Note> NotesOf(const Project& project, const Track& track);

// What an audio track plays, if its song is in `folder`.
std::vector<engine::Sound> SoundsOf(const Track& track, const juce::File& folder);

// How long a clip with `audio` is at `start`, in whole ticks.
engine::Tick LengthOf(const Audio& audio, engine::Tick start, const engine::TempoMap& tempo);
// The earliest that a place of `clip` could begin if more of its start were shown.
engine::Tick EarliestOf(const Clip& clip, const Place& place, const engine::TempoMap& tempo);
// The same place, but from `at`, with all that is left where it was.
Place From(const Clip& clip, Place place, engine::Tick at, const engine::TempoMap& tempo);
// The same place, but until `end`. What is drawn out past where it is over goes round.
Place Until(const Clip& clip, Place place, engine::Tick end, const engine::TempoMap& tempo);
// After the tempo has changed: audio that plays to the end of its file still does.
void KeepPace(Project& project);

// And its clip too, if it is in no other.
void RemovePlace(Track& track, const Place& place);

// Where its last clip ends.
engine::Tick EndOf(const Project& project);

Plugin Describe(const juce::PluginDescription& plugin);

// The plug-in to load for `plugin`, if it is installed and it's clear which one it is.
std::optional<juce::PluginDescription> Find(const Plugin& plugin,
                                            const juce::KnownPluginList& installed);

// A project is a folder. A save that fails leaves the last one as it was. Each plug-in's settings
// are a file there, which is written once and goes when nothing in the folder needs it.
juce::Result Save(const Project& project, const juce::File& folder);
// `project` is changed only if this works.
juce::Result Open(const juce::File& folder, Project& project);

// The sound files of the song in `folder`, whether or not it was ever saved.
juce::File SoundFile(const juce::File& folder, const juce::String& name);
// What to call one there that comes from a file with this name. No other song or undone step can
// have the same, even if its file is missing.
juce::String NewSoundName(const juce::String& from);
// Copies `sound` there, and says what it is called then. One that is there already is used again,
// and another gets a new name.
juce::Result KeepSound(const juce::File& sound, const juce::File& folder, juce::String& name);
// Copies those of them that are there.
juce::Result CopySounds(const std::set<juce::String>& names, const juce::File& from,
                        const juce::File& to);
// Deletes them all if no project is left there. Otherwise they stay, needed or not.
void DropSounds(const juce::File& folder);

// Work that isn't saved yet goes beside the project, and stays until the next Save or Drop.
juce::Result Autosave(const Project& project, const juce::File& folder);
bool HasAutosave(const juce::File& folder);
juce::File AutosaveOf(const juce::File& folder);
juce::Result OpenAutosave(const juce::File& folder, Project& project);
void DropAutosave(const juce::File& folder);
// Moves it to where no autosave goes, or leaves it if it can't. Returns where it is.
juce::File SetAsideAutosave(const juce::File& folder);

}  // namespace project

#endif
