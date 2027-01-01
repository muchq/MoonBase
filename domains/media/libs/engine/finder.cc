#include "domains/media/libs/engine/finder.h"

#include <algorithm>
#include <atomic>
#include <deque>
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
    if (!go_on_({.at = {folder.getFullPathName()}})) return false;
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

// One that is open, or is about to be.
class Opening final : public juce::ThreadPoolJob {
 public:
  Opening(juce::KnownPluginList::CustomScanner& scanner, juce::AudioPluginFormat& format,
          const juce::String& path, juce::WaitableEvent& one_is_over)
      : ThreadPoolJob(path),
        plugin(path),
        scanner_(scanner),
        format_(format),
        one_is_over_(one_is_over) {}

  const juce::String plugin;
  bool alone = true;  // Until another is open at the same time.
  // Once it is over:
  std::atomic<bool> over = false;
  bool fine = false;
  juce::OwnedArray<juce::PluginDescription> found;

 private:
  JobStatus runJob() override {
    fine = scanner_.findPluginTypesFor(format_, found, plugin);
    over = true;
    one_is_over_.signal();
    return jobHasFinished;
  }

  juce::KnownPluginList::CustomScanner& scanner_;
  juce::AudioPluginFormat& format_;
  juce::WaitableEvent& one_is_over_;
};

}  // namespace

juce::StringArray FindPlugins(juce::KnownPluginList& list,
                              juce::KnownPluginList::CustomScanner& scanner,
                              juce::AudioPluginFormat& format, const juce::FileSearchPath& folders,
                              const juce::File& remembered, const GoOn& go_on) {
  Walk walk(format, go_on);
  for (int i = 0; i < folders.getNumPaths(); ++i)
    if (!walk.In(folders[i])) return {};
  std::map<juce::String, juce::String> stamps;
  for (const auto& plugin : walk.found) stamps[plugin.getFullPathName()] = Stamp(plugin);

  juce::XmlElement unchanged("KNOWNPLUGINS");
  auto unknown = stamps;
  if (const auto known = juce::parseXML(remembered))
    for (const auto* entry : known->getChildIterator())
      if (const auto plugin = stamps.find(PathIn(*entry));
          plugin != stamps.end() && plugin->second == entry->getStringAttribute(kStamp)) {
        // Backwards, as the list puts each one that it reads first.
        unchanged.prependChildElement(new juce::XmlElement(*entry));
        unknown.erase(plugin->first);
      }
  list.recreateFromXml(unchanged);
  // So that one that stops this program doesn't lose the others. If it fails, the next time takes
  // longer and finds the same.
  const auto remember = [&] {
    const auto known = list.createXml();
    for (auto* entry : known->getChildIterator())
      if (const auto plugin = stamps.find(PathIn(*entry)); plugin != stamps.end())
        entry->setAttribute(kStamp, plugin->second);
    remembered.getParentDirectory().createDirectory();
    known->writeTo(remembered);
  };
  remember();

  Search search{.at = {}, .done = 0, .all = static_cast<int>(unknown.size())};
  juce::StringArray empty;
  std::deque<juce::String> waiting, broken;
  for (const auto& [plugin, stamp] : unknown) waiting.push_back(plugin);
  juce::WaitableEvent over;
  std::vector<std::unique_ptr<Opening>> open;  // The pool goes first, and waits for them.
  // All but one of the processors, as the player may be playing already.
  const int most = std::clamp(juce::SystemStats::getNumCpus() - 1, 2, 8);
  juce::ThreadPool pool(most);
  for (auto at_once = static_cast<size_t>(most); !waiting.empty() || !open.empty();) {
    while (!waiting.empty() && open.size() < at_once) {
      open.push_back(std::make_unique<Opening>(scanner, format, waiting.front(), over));
      waiting.pop_front();
      if (open.size() > 1)
        for (const auto& each : open) each->alone = false;
      pool.addJob(open.back().get(), false);
    }
    search.at.clear();
    for (const auto& each : open) search.at.add(each->plugin);
    if (!go_on(search)) {
      pool.removeAllJobs(true, -1);
      return empty;
    }
    over.wait(kPollMs);
    std::erase_if(open, [&](const auto& each) {
      if (!each->over) return false;
      pool.waitForJobToFinish(each.get(), -1);
      if (!each->fine && !each->alone) {
        broken.push_back(each->plugin);
        return true;
      }
      ++search.done;
      for (const auto* const found : each->found) list.addType(*found);
      if (!each->fine)
        list.addToBlacklist(each->plugin);
      else if (each->found.isEmpty())
        empty.add(each->plugin);
      remember();
      return true;
    });
    if (waiting.empty() && open.empty()) {
      waiting.swap(broken);
      at_once = 1;
    }
  }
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
