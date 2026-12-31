#include "domains/media/apps/studio/search.h"

#include <memory>
#include <utility>

#include "domains/media/libs/engine/finder.h"
#include "domains/media/libs/engine/scanner.h"

namespace studio {

juce::Array<juce::PluginDescription> Installed(const juce::File& program,
                                               const juce::File& remembered) {
  juce::KnownPluginList list;
  list.setCustomScanner(std::make_unique<engine::Scanner>(program));
  juce::VST3PluginFormatHeadless format;
  engine::FindPlugins(list, format, format.getDefaultLocationsToSearch(), remembered);
  return list.getTypes();
}

Search::Search(juce::File program, juce::File remembered, Done done)
    : ThreadPoolJob("search"),
      program_(std::move(program)),
      remembered_(std::move(remembered)),
      done_(std::move(done)) {
  pool_.addJob(this, false);
}

Search::~Search() { pool_.removeAllJobs(true, -1); }

juce::ThreadPoolJob::JobStatus Search::runJob() {
  auto installed = Installed(program_, remembered_);
  if (!shouldExit())
    juce::MessageManager::callAsync(
        [self = juce::WeakReference<Search>(this), found = std::move(installed)] {
          if (self != nullptr) self->done_(found);
        });
  return jobHasFinished;
}

}  // namespace studio
