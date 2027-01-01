#include "domains/media/apps/studio/effects.h"

#include <algorithm>
#include <utility>

#include "domains/media/apps/studio/choices.h"

namespace studio {
namespace {

using audio::look::kGrid;

constexpr int kName = 9 * kGrid, kAdd = 11 * kGrid, kWidest = 12 * kGrid, kGap = kGrid / 2;

void Open(juce::PopupMenu menu, juce::Component& from) {
  menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(from));
}

}  // namespace

struct Effects::Each {
  Each(Effects& all, int effect)
      : id(effect), key("effect " + juce::String(id), "Effect", audio::Showing(text), [this, &all] {
          Open(all.MenuOf(id), key);
        }) {}

  const int id;
  juce::String text;  // As shown.
  audio::Key key;
};

Effects::Effects(Session& session, Of of)
    : session_(session),
      of_(of),
      add_("add", of == Of::kMix ? "Add an effect to the mix" : "Add an effect to the track",
           audio::Words("Add effect"), [this] { Open(Adds(), add_); }) {
  setComponentID(of == Of::kMix ? "mix effects" : "track effects");
  setFocusContainerType(FocusContainerType::focusContainer);
  addAndMakeVisible(add_);
}

Effects::~Effects() = default;

void Effects::Refresh() {
  const auto* const chosen = project::Find(session_.song(), session_.track());
  const juce::String name = of_ == Of::kMix ? "Mix" : chosen ? chosen->name : juce::String();
  if (std::exchange(name_, name) != name) repaint();
  setTitle("Effects on " + (of_ == Of::kMix ? "the mix" : name));
  const auto* const effects = project::EffectsOf(session_.song(), track());
  add_.setEnabled(effects != nullptr);
  static const std::vector<project::Effect> kNone;
  const auto& now = effects ? *effects : kNone;
  if (!std::ranges::equal(all_, now, {}, &Each::id, &project::Effect::id)) {
    all_.clear();
    for (const auto& effect : now)
      addAndMakeVisible(all_.emplace_back(std::make_unique<Each>(*this, effect.id))->key);
    resized();
  }
  for (size_t i = 0; i < now.size(); ++i) {
    const auto& [id, plugin, on, hears] = now[i];
    auto& [same, text, key] = *all_[i];
    const bool trouble = on && session_.TroubleWith(id).isNotEmpty();
    const auto shown = (trouble ? "! " : "") + plugin.name;
    if (std::exchange(text, shown) != shown) key.repaint();
    key.setTitle(plugin.name + (trouble ? ", which has a problem" : ""));
    key.setToggleState(on, juce::dontSendNotification);
  }
}

juce::PopupMenu Effects::MenuOf(int id) {
  juce::PopupMenu menu;
  const auto* const effects = project::EffectsOf(session_.song(), track());
  if (effects == nullptr) return menu;
  const auto effect = std::ranges::find(*effects, id, &project::Effect::id);
  if (effect == effects->end()) return menu;
  menu.addSectionHeader(effect->plugin.name);
  menu.addItem("Open editor", session_.playing(id), false, [this, id] { session_.ShowEditor(id); });
  menu.addItem("Bypass", true, !effect->on,
               [this, id, on = !effect->on] { session_.TurnEffect(id, on); });
  const auto loaded = session_.engine().tracks().find(id);
  if (effect->hears != 0 ||
      (loaded != session_.engine().tracks().end() && loaded->second.sidechain)) {
    juce::PopupMenu heard;
    const auto add = [&](const juce::String& name, int track) {
      heard.addItem(name, true, effect->hears == track,
                    [this, id, track] { session_.SetHears(id, track); });
    };
    add("Nothing", 0);
    for (const int each : session_.HeardFrom(track()))
      add(project::Find(session_.song(), each)->name, each);
    const auto* const now = project::Find(session_.song(), effect->hears);
    menu.addSubMenu("Sidechain hears " + (now ? now->name : juce::String("nothing")), heard);
  }
  menu.addSeparator();
  menu.addItem("Move left", effect != effects->begin(), false,
               [this, id] { session_.MoveEffect(id, -1); });
  menu.addItem("Move right", effect + 1 != effects->end(), false,
               [this, id] { session_.MoveEffect(id, 1); });
  menu.addSeparator();
  menu.addItem("Remove", [this, id] { session_.RemoveEffect(id); });
  return menu;
}

juce::PopupMenu Effects::Adds() {
  juce::PopupMenu menu;
  if (const auto* const its = project::Find(session_.song(), track()); its && its->mover) {
    menu.addItem("Effects don't change what it moves", false, false, nullptr);
    return menu;
  }
  AddPlugins(
      menu, session_.Effects(), [](const auto&) { return false; },
      [this](const auto& plugin) { session_.AddEffect(track(), plugin); });
  if (menu.getNumItems() == 0) menu.addItem("No effects are installed", false, false, nullptr);
  return menu;
}

std::unique_ptr<juce::AccessibilityHandler> Effects::createAccessibilityHandler() {
  return std::make_unique<juce::AccessibilityHandler>(*this, juce::AccessibilityRole::group);
}

void Effects::paint(juce::Graphics& g) {
  const auto& theme = audio::look::ThemeOf(*this);
  g.setFont(audio::look::Type());
  g.setColour(theme.ink);
  g.drawText(name_, words_, juce::Justification::centredLeft, true);
}

void Effects::resized() {
  auto area = getLocalBounds();
  words_ = area.removeFromLeft(kName).withTrimmedRight(kGap);
  if (!all_.empty()) {
    const int room = (area.getWidth() - kAdd) / static_cast<int>(all_.size());
    for (const auto& each : all_)
      each->key.setBounds(area.removeFromLeft(std::min(room, kWidest)).withTrimmedRight(kGap));
  }
  add_.setBounds(area.removeFromLeft(kAdd));
}

}  // namespace studio
