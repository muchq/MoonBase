#ifndef DOMAINS_MEDIA_LIBS_ENGINE_JOB_H
#define DOMAINS_MEDIA_LIBS_ENGINE_JOB_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <vector>

#include "domains/media/libs/engine/chain.h"
#include "domains/media/libs/engine/curve.h"
#include "domains/media/libs/engine/mix.h"
#include "domains/media/libs/engine/sound.h"
#include "domains/media/libs/engine/timeline.h"

namespace engine {

// It has rung out once it has been this quiet for so long, in seconds. If it never is, it fades out
// over the last second that it has.
inline constexpr float kQuiet = 1e-4f;
inline constexpr double kQuietFor = 2.0, kLongestRing = 30.0;

// Part of a song, to be written to files that all begin and end together. All of its tracks play in
// one mix, whichever files there are. A track goes by its place from 1, and a bus by its own from
// -1 down.
struct Job {
  struct Effect {
    juce::PluginDescription plugin;
    juce::MemoryBlock settings;
    int hears = 0;  // As Link has it.
    Curves curves = {};
  };
  // Or a track without an instrument.
  struct Bus {
    Mix mix = {};
    std::vector<Effect> effects = {};  // In order.
    Send out = {};
    std::vector<Send> sends = {};
    Curves curves = {};
    std::vector<Sound> sounds = {};
  };
  struct Track {
    juce::PluginDescription plugin;
    juce::MemoryBlock settings;
    std::vector<Note> notes;
    Mix mix = {};
    std::vector<Effect> effects = {};
    Send out = {};
    std::vector<Send> sends = {};
    Curves curves = {};
    bool signals = false;  // As Chain has it.
  };
  struct Output {
    juce::File file;
    int track = 0;  // Or the bus, whose part of what it goes to it has. Of 0, the mix.
  };
  std::vector<Track> tracks = {};
  std::vector<Bus> buses = {};
  // Of the mix. Only its file has these.
  std::vector<Effect> effects = {};
  Mix mix = {};
  Curves curves = {};
  std::vector<Output> outputs = {};
  // What tracks that aren't in it have from the last time. These go as the others come.
  std::vector<juce::File> gone = {};
  Timeline timeline = {};  // Without its loop and its clicks.
  Tick from = 0, to = 0;
  bool rings = false;  // Goes on after the end until nothing sounds any more.
  double rate = 48000;
};

// Calls `with` with every plug-in of a job, a track or an effect, and its number. The tracks come
// first, so each has its place from 1.
template <typename AJob, typename With>
void ForEachPlugin(AJob& job, With with) {
  int number = 0;
  for (auto& track : job.tracks) with(track, ++number);
  for (auto& track : job.tracks)
    for (auto& effect : track.effects) with(effect, ++number);
  for (auto& bus : job.buses)
    for (auto& effect : bus.effects) with(effect, ++number);
  for (auto& effect : job.effects) with(effect, ++number);
}

}  // namespace engine

#endif
