#include "domains/media/apps/studio/choices.h"

#include <map>
#include <tuple>
#include <utility>

namespace studio {

void AddPlugins(juce::PopupMenu& menu, const juce::Array<juce::PluginDescription>& plugins,
                const std::function<bool(const juce::PluginDescription&)>& ticked,
                const Choose& choose) {
  // Ours first, and those that don't say last.
  const auto place = [](const juce::String& maker) {
    return std::tuple(maker != "MuchQ", maker.isEmpty(), maker.toLowerCase(), maker);
  };
  std::map<decltype(place({})), std::pair<juce::PopupMenu, bool>> makers;
  for (const auto& plugin : plugins) {
    auto& [its, chosen] = makers[place(plugin.manufacturerName)];
    its.addItem(plugin.name, true, ticked(plugin), [choose, plugin] { choose(plugin); });
    chosen |= ticked(plugin);
  }
  for (const auto& [maker, its] : makers) {
    const auto& name = std::get<3>(maker);
    menu.addSubMenu(name.isEmpty() ? "Other" : name, its.first, true, nullptr, its.second);
  }
}

}  // namespace studio
