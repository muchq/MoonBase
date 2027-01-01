#include "domains/media/apps/studio/choices.h"

#include <map>
#include <tuple>
#include <utility>

namespace studio {

void AddPlugins(juce::PopupMenu& menu, const juce::Array<juce::PluginDescription>& plugins,
                const std::function<bool(const juce::PluginDescription&)>& ticked,
                const Choose& choose) {
  const auto add = [&](juce::PopupMenu& to, const juce::PluginDescription& plugin) {
    to.addItem(plugin.name, true, ticked(plugin), [choose, plugin] { choose(plugin); });
  };
  if (plugins.size() <= kMostInOneMenu) {
    for (const auto& plugin : plugins) add(menu, plugin);
    return;
  }
  // By maker, the first of them first and those that don't say last.
  const auto& first = plugins.getReference(0).manufacturerName;
  const auto place = [&](const juce::String& maker) {
    return std::tuple(maker != first, maker.isEmpty(), maker.toLowerCase(), maker);
  };
  std::map<decltype(place(first)), std::pair<juce::PopupMenu, bool>> makers;
  for (const auto& plugin : plugins) {
    auto& [its, chosen] = makers[place(plugin.manufacturerName)];
    add(its, plugin);
    chosen |= ticked(plugin);
  }
  for (const auto& [maker, its] : makers) {
    const auto& name = std::get<3>(maker);
    menu.addSubMenu(name.isEmpty() ? "Others" : name, its.first, true, nullptr, its.second);
  }
}

}  // namespace studio
