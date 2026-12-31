#ifndef DOMAINS_MEDIA_LIBS_ENGINE_JOB_H
#define DOMAINS_MEDIA_LIBS_ENGINE_JOB_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <vector>

#include "domains/media/libs/engine/timeline.h"

namespace engine {

// Part of a song, to be written to files that all begin and end together.
struct Job {
  struct Track {
    juce::PluginDescription plugin;
    juce::MemoryBlock settings;
    std::vector<Note> notes;
  };
  struct Output {
    juce::File file;
    std::vector<Track> tracks;
  };
  std::vector<Output> outputs = {};
  Timeline timeline = {};  // Without its loop and its clicks.
  Tick from = 0, to = 0;
  bool rings = false;  // Goes on after the end until nothing sounds any more.
  double rate = 48000;
};

}  // namespace engine

#endif
