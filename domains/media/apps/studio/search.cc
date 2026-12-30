#include "domains/media/apps/studio/search.h"

#include <memory>
#include <utility>

#include "domains/media/libs/engine/finder.h"
#include "domains/media/libs/engine/scanner.h"

namespace studio {

Search::Search(juce::File program, juce::File remembered, Done done)
    : ThreadPoolJob("search"),
      program_(std::move(program)),
      remembered_(std::move(remembered)),
      done_(std::move(done)) {
  pool_.addJob(this, false);
}

Search::~Search() { pool_.removeAllJobs(true, -1); }

juce::ThreadPoolJob::JobStatus Search::runJob() {
  juce::KnownPluginList list;
  list.setCustomScanner(std::make_unique<engine::Scanner>(program_));
  juce::VST3PluginFormatHeadless format;
  engine::FindPlugins(list, format, format.getDefaultLocationsToSearch(), remembered_);
  if (!shouldExit())
    juce::MessageManager::callAsync(
        [self = juce::WeakReference<Search>(this), found = list.getTypes()] {
          if (self != nullptr) self->done_(found);
        });
  return jobHasFinished;
}

}  // namespace studio
