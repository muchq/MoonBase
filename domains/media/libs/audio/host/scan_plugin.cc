#include <unistd.h>

#include "domains/media/libs/audio/host/scanner.h"

// scan_plugin FORMAT PLUGIN REPORT SECONDS. Scanner runs it.
int main(int argc, char** argv) {
  if (argc != 5) return 1;
  alarm(static_cast<unsigned>(juce::String(argv[4]).getIntValue()));
  const juce::ScopedJuceInitialiser_GUI juce;
  return audio::host::ScanPlugin(juce::String::fromUTF8(argv[1]), juce::String::fromUTF8(argv[2]),
                                 juce::File(juce::String::fromUTF8(argv[3])));
}
