#ifndef DOMAINS_MEDIA_LIBS_ENGINE_SCANNER_H
#define DOMAINS_MEDIA_LIBS_ENGINE_SCANNER_H

#include <juce_audio_processors/juce_audio_processors.h>

namespace engine {

// Opens each plug-in in a process of its own, so one that crashes or hangs is skipped and
// the rest still load. Give it to FindPlugins, which remembers the ones to skip. Several threads
// may use it at once.
class Scanner final : public juce::KnownPluginList::CustomScanner {
 public:
  // `program` calls Help.
  explicit Scanner(juce::File program,
                   juce::RelativeTime patience = juce::RelativeTime::seconds(30));

  // False if the plug-in is to be skipped from now on. If the scan was cancelled or `program`
  // can't run, that isn't the plug-in's fault: true, with nothing found.
  bool findPluginTypesFor(juce::AudioPluginFormat& format,
                          juce::OwnedArray<juce::PluginDescription>& found,
                          const juce::String& plugin) override;

 private:
  const juce::File program_;
  const juce::RelativeTime patience_;
};

// What Help does for a Scanner: writes what `plugin` has in it to `report`. Returns its exit code.
int ScanPlugin(const juce::String& format, const juce::String& plugin, const juce::File& report);

}  // namespace engine

#endif
