#include "domains/media/libs/engine/finder.h"

#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <system_error>
#include <vector>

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

// Looks in folders, and in those inside them, for the plug-ins of a format.
class Walk final {
 public:
  Walk(juce::AudioPluginFormat& format, const GoOn& go_on) : format_(format), go_on_(go_on) {}

  // False if it was stopped.
  bool In(const juce::File& folder) {
    if (!New(folder)) return true;
    if (!go_on_(folder.getFullPathName())) return false;
    for (const auto& entry :
         juce::RangedDirectoryIterator(folder, false, "*", juce::File::findFilesAndDirectories)) {
      const auto& file = entry.getFile();
      if (format_.fileMightContainThisPluginType(file.getFullPathName())) {
        // By its own name, as one doesn't load by another.
        if (const auto real = New(file)) found.push_back(*real);
      } else if (entry.isDirectory() && !In(file)) {
        return false;
      }
    }
    return true;
  }

  std::vector<juce::File> found;

 private:
  // What it leads to, if that is there and hasn't been looked at.
  std::optional<juce::File> New(const juce::File& file) {
    std::error_code none;
    const auto real = std::filesystem::canonical(file.getFullPathName().toStdString(), none);
    if (none || !seen_.insert(real).second) return {};
    return juce::File(juce::String(real.string()));
  }

  juce::AudioPluginFormat& format_;
  const GoOn& go_on_;
  std::set<std::filesystem::path> seen_;
};

}  // namespace

juce::StringArray FindPlugins(juce::KnownPluginList& list, juce::AudioPluginFormat& format,
                              const juce::FileSearchPath& folders, const juce::File& remembered,
                              const GoOn& go_on) {
  Walk walk(format, go_on);
  for (int i = 0; i < folders.getNumPaths(); ++i)
    if (!walk.In(folders[i])) return {};
  std::map<juce::String, juce::String> stamps;
  for (const auto& plugin : walk.found) stamps[plugin.getFullPathName()] = Stamp(plugin);

  juce::XmlElement unchanged("KNOWNPLUGINS");
  if (const auto known = juce::parseXML(remembered))
    for (const auto* entry : known->getChildIterator())
      if (const auto plugin = stamps.find(PathIn(*entry));
          plugin != stamps.end() && plugin->second == entry->getStringAttribute(kStamp))
        // Backwards, as the list puts each one that it reads first.
        unchanged.prependChildElement(new juce::XmlElement(*entry));
  list.recreateFromXml(unchanged);

  juce::StringArray empty;
  for (const auto& [plugin, stamp] : stamps) {
    if (!go_on(plugin)) break;
    juce::OwnedArray<juce::PluginDescription> found;
    list.scanAndAddFile(plugin, true, found, format);
    if (found.isEmpty() && !list.getBlacklistedFiles().contains(plugin)) empty.add(plugin);
  }

  const auto known = list.createXml();
  for (auto* entry : known->getChildIterator())
    if (const auto plugin = stamps.find(PathIn(*entry)); plugin != stamps.end())
      entry->setAttribute(kStamp, plugin->second);
  // If this fails, the next time takes longer and finds the same.
  remembered.getParentDirectory().createDirectory();
  known->writeTo(remembered);
  return empty;
}

void Forget(const juce::File& remembered, const juce::String& plugin) {
  const auto known = juce::parseXML(remembered);
  if (known == nullptr) return;
  for (auto* entry = known->getFirstChildElement(); entry != nullptr;) {
    auto* const next = entry->getNextElement();
    if (PathIn(*entry) == plugin) known->removeChildElement(entry, true);
    entry = next;
  }
  known->writeTo(remembered);
}

}  // namespace engine
