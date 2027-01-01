#ifndef DOMAINS_MEDIA_APPS_STUDIO_RENDER_H
#define DOMAINS_MEDIA_APPS_STUDIO_RENDER_H

#include <juce_core/juce_core.h>

#include <optional>

#include "domains/media/libs/engine/exporter.h"

namespace studio {

// If the arguments are `render SONG -o FILE`, writes the song as the app would export it, with no
// window, and returns the exit code. `program` and `remembered` as for Installed.
std::optional<int> Render(int argc, char** argv, const juce::File& program,
                          const juce::StringArray& folders, const juce::File& remembered);

// Whether it was stopped by `signal`, which is 0 if none came. That also goes to the process with
// the plug-ins, so it can look as if the export had failed.
bool WasStopped(int signal, const std::optional<engine::Exporter::End>& end);

}  // namespace studio

#endif
