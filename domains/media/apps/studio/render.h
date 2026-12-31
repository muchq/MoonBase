#ifndef DOMAINS_MEDIA_APPS_STUDIO_RENDER_H
#define DOMAINS_MEDIA_APPS_STUDIO_RENDER_H

#include <juce_core/juce_core.h>

#include <optional>

namespace studio {

// If the arguments are `render SONG -o FILE`, writes the song as the app would export it, with no
// window, and returns the exit code. `program` and `remembered` as for Installed.
std::optional<int> Render(int argc, char** argv, const juce::File& program,
                          const juce::File& remembered);

}  // namespace studio

#endif
