#ifndef DOMAINS_MEDIA_APPS_STUDIO_CHOICES_H
#define DOMAINS_MEDIA_APPS_STUDIO_CHOICES_H

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace studio {

// More plug-ins than this are in a menu of each maker's.
inline constexpr int kMostInOneMenu = 24;

using Choose = std::function<void(const juce::PluginDescription&)>;
// In the order that they come. `ticked` is the one chosen now, if any.
void AddPlugins(juce::PopupMenu& menu, const juce::Array<juce::PluginDescription>& plugins,
                const std::function<bool(const juce::PluginDescription&)>& ticked,
                const Choose& choose);

}  // namespace studio

#endif
