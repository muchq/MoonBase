#include "domains/media/libs/engine/helper.h"

#include <unistd.h>

#include <string_view>

#include "domains/media/libs/engine/modes.h"
#include "domains/media/libs/engine/renderer.h"
#include "domains/media/libs/engine/scanner.h"
#include "domains/media/libs/engine/server.h"

namespace engine {

std::optional<int> Help(int argc, char** argv) {
  const std::string_view mode = argc < 2 ? "" : argv[1];
  if (mode == kEngineMode) return Serve();
  if (mode == kRenderMode) return ServeRender();
  if (mode != kScanMode) return std::nullopt;
  if (argc != 6) return 1;
  alarm(static_cast<unsigned>(juce::String(argv[5]).getIntValue()));
  const juce::ScopedJuceInitialiser_GUI juce;
  return ScanPlugin(juce::String::fromUTF8(argv[2]), juce::String::fromUTF8(argv[3]),
                    juce::File(juce::String::fromUTF8(argv[4])));
}

}  // namespace engine
