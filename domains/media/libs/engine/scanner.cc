#include "domains/media/libs/engine/scanner.h"

#include <memory>
#include <utility>

#include "domains/media/libs/engine/modes.h"

namespace engine {
namespace {

constexpr char kReport[] = "PLUGINS";

}  // namespace

Scanner::Scanner(juce::File program, juce::RelativeTime patience)
    : program_(std::move(program)), patience_(patience) {}

bool Scanner::findPluginTypesFor(juce::AudioPluginFormat& format,
                                 juce::OwnedArray<juce::PluginDescription>& found,
                                 const juce::String& plugin) {
  // A file, as a plug-in may print whatever it likes. ScanPlugin makes it just before it opens
  // the plug-in, and fills it in at the end.
  const juce::TemporaryFile temporary(".xml");
  const auto& report = temporary.getFile();
  juce::ChildProcess process;
  // It gives up by itself a little later, in case the app isn't there to stop it.
  const auto limit = static_cast<int>(patience_.inSeconds()) + 5;
  if (!process.start(juce::StringArray{program_.getFullPathName(), kScanMode, format.getName(),
                                       plugin, report.getFullPathName(), juce::String(limit)},
                     0))
    return true;
  const auto deadline = juce::Time::getMillisecondCounterHiRes() + patience_.inMilliseconds();
  while (!process.waitForProcessToFinish(50)) {
    const bool cancelled = shouldExit();
    if (!cancelled && juce::Time::getMillisecondCounterHiRes() < deadline) continue;
    process.kill();
    process.waitForProcessToFinish(1000);
    if (cancelled) return true;
    break;
  }
  const auto plugins = juce::parseXMLIfTagMatches(report, kReport);
  if (plugins == nullptr) return !report.existsAsFile();
  for (const auto* entry : plugins->getChildIterator()) {
    auto description = std::make_unique<juce::PluginDescription>();
    if (description->loadFromXml(*entry)) found.add(std::move(description));
  }
  return true;
}

int ScanPlugin(const juce::String& format, const juce::String& plugin, const juce::File& report) {
  juce::AudioPluginFormatManager formats;
  juce::addHeadlessDefaultFormatsToManager(formats);
  juce::XmlElement plugins(kReport);
  if (report.create().failed()) return 1;
  for (auto* candidate : formats.getFormats()) {
    if (candidate->getName() != format) continue;
    juce::OwnedArray<juce::PluginDescription> found;
    candidate->findAllTypesForFile(found, plugin);
    for (const auto* description : found)
      plugins.addChildElement(description->createXml().release());
  }
  if (plugins.writeTo(report)) return 0;
  report.deleteFile();  // The disk is full, and that isn't the plug-in's fault.
  return 1;
}

}  // namespace engine
