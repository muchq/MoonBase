#include "domains/media/apps/studio/choices.h"

#include <algorithm>
#include <map>
#include <utility>

namespace studio {

void AddPlugins(juce::PopupMenu& menu, const juce::Array<juce::PluginDescription>& plugins,
                const std::function<bool(const juce::PluginDescription&)>& ticked,
                const Choose& choose) {
  auto sorted = plugins;
  std::ranges::stable_sort(sorted, {},
                           [](const auto& plugin) { return plugin.name.toLowerCase(); });
  struct Maker {
    juce::String name;
    juce::PopupMenu menu;
    bool ticked = false;
  };
  // Those that don't say are last. Each is written as its first plug-in has it.
  std::map<std::pair<bool, juce::String>, Maker> makers;
  for (const auto& plugin : sorted) {
    const auto name = plugin.manufacturerName.trim();
    const auto key = name.toLowerCase();
    auto& maker = makers.try_emplace({key.isEmpty(), key}, name).first->second;
    const bool now = ticked(plugin);
    maker.menu.addItem(plugin.name, true, now, [choose, plugin] { choose(plugin); });
    maker.ticked |= now;
  }
  for (const auto& [key, maker] : makers)
    menu.addSubMenu(maker.name.isEmpty() ? "Other" : maker.name, maker.menu, true, nullptr,
                    maker.ticked);
}

}  // namespace studio
