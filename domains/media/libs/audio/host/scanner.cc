#include "domains/media/libs/audio/host/scanner.h"

#include <memory>
#include <utility>

namespace audio::host {
namespace {

// What juce::ChildProcess says of a program that never started.
constexpr juce::uint32 kNeverRan = 255;

constexpr char kReport[] = "PLUGINS";

}  // namespace

Scanner::Scanner(juce::File program, juce::RelativeTime patience)
    : program_(std::move(program)), patience_(patience) {}

bool Scanner::findPluginTypesFor(juce::AudioPluginFormat& format,
                                 juce::OwnedArray<juce::PluginDescription>& found,
                                 const juce::String& plugin) {
  // A file, as a plug-in may print whatever it likes.
  const juce::TemporaryFile report(".xml");
  juce::ChildProcess process;
  if (!process.start(juce::StringArray{program_.getFullPathName(), format.getName(), plugin,
                                       report.getFile().getFullPathName()},
                     0))
    return true;
  const auto deadline = juce::Time::getMillisecondCounterHiRes() + patience_.inMilliseconds();
  while (!process.waitForProcessToFinish(50)) {
    const bool cancelled = shouldExit();
    if (!cancelled && juce::Time::getMillisecondCounterHiRes() < deadline) continue;
    process.kill();
    process.waitForProcessToFinish(1000);
    return cancelled;
  }
  // Only a scan that got to the end leaves a whole report.
  const auto plugins = juce::parseXMLIfTagMatches(report.getFile(), kReport);
  if (plugins == nullptr) return process.getExitCode() == kNeverRan;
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
  for (auto* candidate : formats.getFormats()) {
    if (candidate->getName() != format) continue;
    juce::OwnedArray<juce::PluginDescription> found;
    candidate->findAllTypesForFile(found, plugin);
    for (const auto* description : found)
      plugins.addChildElement(description->createXml().release());
  }
  return plugins.writeTo(report) ? 0 : 1;
}

}  // namespace audio::host
