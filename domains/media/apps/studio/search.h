#ifndef DOMAINS_MEDIA_APPS_STUDIO_SEARCH_H
#define DOMAINS_MEDIA_APPS_STUDIO_SEARCH_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>

namespace studio {

// Every plug-in on this computer. `program` as for engine::Scanner, and `remembered` as for
// engine::FindPlugins.
juce::Array<juce::PluginDescription> Installed(const juce::File& program,
                                               const juce::File& remembered);

// Looks for the plug-ins on this computer, on a thread of its own.
class Search final : private juce::ThreadPoolJob {
 public:
  using Done = std::function<void(const juce::Array<juce::PluginDescription>&)>;

  // As Installed. `done` is called on the message thread, unless this has gone by then.
  Search(juce::File program, juce::File remembered, Done done);
  ~Search() override;

 private:
  JobStatus runJob() override;

  const juce::File program_, remembered_;
  const Done done_;
  juce::ThreadPool pool_{1};
  JUCE_DECLARE_WEAK_REFERENCEABLE(Search)
};

}  // namespace studio

#endif
