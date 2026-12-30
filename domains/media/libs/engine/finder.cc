#include "domains/media/libs/engine/finder.h"

#include <map>
#include <memory>

namespace engine {
namespace {

constexpr char kStamp[] = "stamp";

// The path of a plug-in in the list's XML, or of one to skip.
juce::String PathIn(const juce::XmlElement& entry) {
  return entry.getStringAttribute("file", entry.getStringAttribute("id"));
}

// Differs once any of the plug-in's programs does. JUCE looks only at the bundle's own time, which
// copying a new version over it doesn't change.
juce::String Stamp(const juce::File& bundle) {
  juce::int64 stamp = bundle.getLastModificationTime().toMilliseconds();
  for (const auto& folder :
       bundle.getChildFile("Contents").findChildFiles(juce::File::findDirectories, false))
    for (const auto& file : folder.findChildFiles(juce::File::findFiles, false))
      stamp += file.getLastModificationTime().toMilliseconds() + file.getSize();
  return juce::String(stamp);
}

}  // namespace

void FindPlugins(juce::KnownPluginList& list, juce::AudioPluginFormat& format,
                 const juce::FileSearchPath& folders, const juce::File& remembered) {
  std::map<juce::String, juce::String> stamps;
  for (const auto& plugin : format.searchPathsForPlugins(folders, true, false))
    stamps[plugin] = Stamp(plugin);

  juce::XmlElement unchanged("KNOWNPLUGINS");
  if (const auto known = juce::parseXML(remembered))
    for (const auto* entry : known->getChildIterator())
      if (const auto plugin = stamps.find(PathIn(*entry));
          plugin != stamps.end() && plugin->second == entry->getStringAttribute(kStamp))
        // Backwards, as the list puts each one that it reads first.
        unchanged.prependChildElement(new juce::XmlElement(*entry));
  list.recreateFromXml(unchanged);

  juce::OwnedArray<juce::PluginDescription> found;
  for (const auto& [plugin, stamp] : stamps) list.scanAndAddFile(plugin, true, found, format);

  const auto known = list.createXml();
  for (auto* entry : known->getChildIterator())
    if (const auto plugin = stamps.find(PathIn(*entry)); plugin != stamps.end())
      entry->setAttribute(kStamp, plugin->second);
  // If this fails, the next time takes longer and finds the same.
  remembered.getParentDirectory().createDirectory();
  known->writeTo(remembered);
}

}  // namespace engine
