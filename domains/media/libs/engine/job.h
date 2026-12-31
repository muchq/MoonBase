#ifndef DOMAINS_MEDIA_LIBS_ENGINE_JOB_H
#define DOMAINS_MEDIA_LIBS_ENGINE_JOB_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <vector>

#include "domains/media/libs/engine/mix.h"
#include "domains/media/libs/engine/timeline.h"

namespace engine {

// Part of a song, to be written to files that all begin and end together. All of its tracks play in
// one mix, whichever files there are.
struct Job {
  struct Track {
    juce::PluginDescription plugin;
    juce::MemoryBlock settings;
    std::vector<Note> notes;
    Mix mix = {};
  };
  struct Output {
    juce::File file;
    int track = 0;  // The one whose part of the mix it has, by its place from 1. Of 0, the mix.
  };
  std::vector<Track> tracks = {};
  std::vector<Output> outputs = {};
  // What tracks that aren't in it have from the last time. These go as the others come.
  std::vector<juce::File> gone = {};
  Timeline timeline = {};  // Without its loop and its clicks.
  Tick from = 0, to = 0;
  bool rings = false;  // Goes on after the end until nothing sounds any more.
  double rate = 48000;
};

}  // namespace engine

#endif
