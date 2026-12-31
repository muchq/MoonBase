#ifndef DOMAINS_MEDIA_LIBS_ENGINE_EXPORTER_H
#define DOMAINS_MEDIA_LIBS_ENGINE_EXPORTER_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <future>
#include <memory>
#include <vector>

#include "domains/media/libs/engine/job.h"

namespace engine {

class Process;
class Watchdog;

// Writes a song to files in a process of its own, with its own copies of the plug-ins, so the
// engine plays on whatever happens there. A track that adds nothing to the mix gets no file, and
// what was there of it goes. For the message thread.
class Exporter final : private juce::Timer {
 public:
  struct End {
    juce::Result how;
    float peak = 0.0f;  // The loudest sample. Above 1 most players distort it.
  };
  // `program` calls Help. `done` hears how it ended, once, and may delete this. A plug-in may take
  // `patience` over anything that it is asked.
  Exporter(const juce::File& program, Job job, std::function<void(const End&)> done,
           juce::RelativeTime patience = juce::RelativeTime::seconds(30));
  // Before it has ended, this cancels it. Unless it went well, every file is as it was before.
  ~Exporter() override;

  // How much of it is done, up to 1.
  double progress = 0.0;

  // Every kTickMs, by itself.
  void Tick();
  static constexpr int kTickMs = 20;

 private:
  void Finish(const juce::Result& how);
  juce::Result Keep();
  void timerCallback() override { Tick(); }

  std::vector<juce::File> folders_;  // That it made, each before the one that it is in.
  std::vector<std::unique_ptr<juce::TemporaryFile>> files_;
  std::vector<juce::File> gone_;
  juce::StringArray names_;  // Of the plug-ins, in order.
  std::function<void(const End&)> done_;
  const double from_, to_;
  float peak_ = 0.0f;
  std::future<juce::MemoryBlock> packed_;  // The job, until it is sent.
  std::unique_ptr<Process> process_;
  std::unique_ptr<Watchdog> watchdog_;
};

}  // namespace engine

#endif
