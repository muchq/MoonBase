#include "domains/media/libs/audio/host/scanner.h"

// scan_plugin FORMAT PLUGIN REPORT. Scanner runs it.
int main(int argc, char** argv) {
  if (argc != 4) return 1;
  const juce::ScopedJuceInitialiser_GUI juce;
  return audio::host::ScanPlugin(juce::String::fromUTF8(argv[1]), juce::String::fromUTF8(argv[2]),
                                 juce::File(juce::String::fromUTF8(argv[3])));
}
