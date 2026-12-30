#include "domains/media/libs/engine/finder.h"

namespace engine {

void FindPlugins(juce::KnownPluginList& list, juce::AudioPluginFormat& format,
                 const juce::FileSearchPath& folders, const juce::File& remembered) {
  if (const auto known = juce::parseXML(remembered)) list.recreateFromXml(*known);
  for (const auto& plugin : list.getTypesForFormat(format))
    if (!format.doesPluginStillExist(plugin)) list.removeType(plugin);
  // A copy, as this takes from the original.
  for (const auto& skipped : juce::StringArray(list.getBlacklistedFiles()))
    if (!juce::File(skipped).exists()) list.removeFromBlacklist(skipped);

  juce::PluginDirectoryScanner scan(list, format, folders, true, juce::File());
  juce::String name;
  while (scan.scanNextFile(true, name)) {
  }
  // If this fails, the next time takes longer and finds the same.
  remembered.getParentDirectory().createDirectory();
  if (const auto known = list.createXml()) known->writeTo(remembered);
}

}  // namespace engine
