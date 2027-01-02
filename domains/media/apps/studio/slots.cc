#include "domains/media/apps/studio/slots.h"

#include <algorithm>
#include <tuple>
#include <utility>

#include "domains/media/apps/studio/appearance.h"
#include "domains/media/apps/studio/choices.h"
#include "domains/media/libs/engine/mix.h"
#include "domains/media/libs/project/project.h"

namespace studio {
namespace {

namespace look = audio::look;
using look::kGrid;

constexpr int kArrow = 2 * kGrid;

constexpr auto kError = " (error)";
juce::String StateOf(const Session& session, const project::Effect& effect) {
  if (!effect.on) return " (bypassed)";
  return session.TroubleWith(effect.id).isNotEmpty() ? kError : "";
}

// Under the plug-ins to choose, if there may be others. `none` is for when there are none.
void AddWhyNoMore(juce::PopupMenu& menu, const Session& session, const juce::String& none) {
  const bool any = menu.getNumItems() > 0;
  if (any && !session.scanning()) return;
  if (any) menu.addSeparator();
  menu.addItem(any ? "Scanning plug-ins" : none, false, false, nullptr);
}

}  // namespace

Device::Device(const juce::String& id, std::function<bool()> open,
               std::function<void(Device&)> menu)
    : Button("Device"), open_(std::move(open)), menu_(std::move(menu)) {
  setComponentID(id);
  setWantsKeyboardFocus(false);  // The keys may be playing notes.
}

void Device::Show(const juce::String& name, bool on, bool trouble) {
  const auto text = (trouble ? "! " : "") + name;
  const auto last = std::tuple(std::exchange(text_, text), std::exchange(trouble_, trouble),
                               std::exchange(empty_, false));
  if (last != std::tuple(text_, trouble_, empty_)) repaint();
  setTitle(name + (trouble ? ", error" : ""));
  setTooltip(name);  // As there may be no room for all of it.
  setToggleState(on, juce::dontSendNotification);
}

void Device::ShowEmpty(const juce::String& name) {
  if (empty_ && text_ == name) return;
  Show(name, false, false);
  empty_ = true;
  repaint();
}

void Device::clicked(const juce::ModifierKeys& with) {
  if (with.isPopupMenu() || arrow_ || !open_()) menu_(*this);
}

void Device::mouseDown(const juce::MouseEvent& event) {
  arrow_ = event.x >= getWidth() - kArrow;
  Button::mouseDown(event);
}
void Device::mouseUp(const juce::MouseEvent& event) {
  Button::mouseUp(event);  // Which clicks.
  arrow_ = false;
}

std::unique_ptr<juce::AccessibilityHandler> Device::createAccessibilityHandler() {
  using Type = juce::AccessibilityActionType;
  return std::make_unique<juce::AccessibilityHandler>(
      *this, juce::AccessibilityRole::button,
      juce::AccessibilityActions()
          .addAction(Type::press, [this] { triggerClick(); })
          .addAction(Type::showMenu, [this] { menu_(*this); }));
}

void Device::paintButton(juce::Graphics& g, bool highlighted, bool) {
  const auto& theme = look::ThemeOf(*this);
  auto area = getLocalBounds();
  // Beside keys it is like them, and small in a row.
  const bool key = getHeight() > 2 * kGrid;
  const auto box = key ? area.toFloat() : area.toFloat().reduced(0.5f);
  const float round = key ? 3.0f : 2.0f;
  const bool on = getToggleState();
  if (on) {
    const auto face = key ? theme.key : theme.knob;
    g.setColour(highlighted ? face.interpolatedWith(theme.ink, 0.08f) : face);
    g.fillRoundedRectangle(box, round);
  } else {
    g.setColour(theme.muted.withAlpha(highlighted ? 0.6f : 0.2f));
    g.drawRoundedRectangle(box.reduced(key ? 0.5f : 0.0f), round, 1.0f);
  }
  const auto ink = highlighted ? theme.ink : theme.muted;
  g.setColour(ink);
  if (highlighted) look::DrawChevron(g, area.removeFromRight(kArrow).toFloat().getCentre(), 0.0f);
  g.setColour(trouble_      ? Warning(theme)
              : on          ? theme.ink
              : highlighted ? ink
                            : ink.withAlpha(0.75f));
  g.setFont(look::Type(key ? look::kTextSize : look::kSmall));
  g.drawFittedText(text_, area.reduced(key ? kGrid : kGrid / 2, 0),
                   juce::Justification::centredLeft, 1, 0.85f);
}

TrackSlots::TrackSlots(Session& of, std::function<int()> which, std::function<void()> choose,
                       const Open& open)
    : session(of),
      track(std::move(which)),
      instrument(
          "instrument",
          [this, choose] {
            choose();
            return OpenEditor(session, track());
          },
          [this, choose, &open](Device& slot) {
            choose();
            open(InstrumentMenu(session, track()), &slot);
          }),
      effects(
          "effects", [] { return false; },
          [this, choose, &open](Device& slot) {
            choose();
            open(ChainMenu(session, track()), &slot);
          }) {}

void TrackSlots::Refresh() {
  ShowInstrument(instrument, session, track());
  const auto* const its = project::Find(session.song(), track());
  const auto& all = *project::EffectsOf(session.song(), track());
  effects.setVisible(!its || !its->mover || !all.empty());  // It may have had them before.
  if (all.empty()) return effects.ShowEmpty("+ FX");
  bool on = false, trouble = false;
  juce::StringArray names;
  for (const auto& effect : all) {
    const auto state = StateOf(session, effect);
    on |= effect.on;
    trouble |= state == kError;
    names.add(effect.plugin.name + state);
  }
  // How many, as there is room for little else, and which under the mouse.
  effects.Show("FX " + juce::String(static_cast<int>(all.size())), on, trouble);
  effects.setTooltip(names.joinIntoString(", "));
}

void TrackSlots::Place(juce::Rectangle<int> row) {
  effects.setBounds(row.removeFromRight(7 * kGrid));
  instrument.setBounds(row.withTrimmedRight(kGrid / 2));
}

juce::PopupMenu::Options Beside(juce::Component* from) {
  const auto options = juce::PopupMenu::Options();
  return from ? options.withTargetComponent(*from).withDeletionCheck(*from)
              : options.withMousePosition();
}

void ShowInstrument(Device& slot, const Session& session, int track) {
  const auto* const its = project::Find(session.song(), track);
  slot.setVisible(its && !its->bus && !its->audio);
  if (its && its->instrument)
    slot.Show(its->instrument->name, true, session.TroubleWith(track).isNotEmpty());
  else
    slot.ShowEmpty("+ Instrument");
}

bool AddTrackToAsk(Session& session) {
  const int last = session.track();
  session.AddTrack();
  return session.track() != last && !session.Instruments().isEmpty();
}

bool OpenEditor(Session& session, int plugin) {
  if (!session.playing(plugin)) return false;
  session.ShowEditor(plugin);
  return true;
}

juce::PopupMenu InstrumentsMenu(Session& session, int track) {
  juce::PopupMenu menu;
  const auto* const its = project::Find(session.song(), track);
  auto plugins = session.Instruments();
  if (its && its->mover) plugins.addArray(session.Others());
  AddPlugins(
      menu, plugins,
      [&](const auto& plugin) {
        return its && its->instrument && its->instrument->SameAs(project::Describe(plugin));
      },
      [&session, track](const auto& plugin) {
        // It may have gone while this was open.
        if (project::Find(session.song(), track) == nullptr) return;
        session.Select(track);
        session.SetInstrument(plugin);
      });
  AddWhyNoMore(menu, session, session.NoInstruments());
  return menu;
}

juce::PopupMenu InstrumentMenu(Session& session, int track) {
  const auto* const its = project::Find(session.song(), track);
  if (its == nullptr || !its->instrument) return InstrumentsMenu(session, track);
  juce::PopupMenu menu;
  menu.addSectionHeader(its->instrument->name);
  menu.addItem("Open Editor", session.playing(track), false,
               [&session, track] { session.ShowEditor(track); });
  menu.addSubMenu("Replace", InstrumentsMenu(session, track));
  return menu;
}

juce::PopupMenu EffectsMenu(Session& session, int track) {
  juce::PopupMenu menu;
  if (const auto* const its = project::Find(session.song(), track); its && its->mover) {
    menu.addItem("Not available on modulator tracks", false, false, nullptr);
    return menu;
  }
  AddPlugins(
      menu, session.Effects(), [](const auto&) { return false; },
      [&session, track](const auto& plugin) { session.AddEffect(track, plugin); });
  AddWhyNoMore(menu, session, session.NoEffects());
  return menu;
}

juce::PopupMenu EffectMenu(Session& session, int id) {
  juce::PopupMenu menu;
  const auto& song = session.song();
  const auto has = [&](int track) {
    const auto* const effects = project::EffectsOf(song, track);
    return effects && std::ranges::find(*effects, id, &project::Effect::id) != effects->end();
  };
  const auto with =
      std::ranges::find_if(song.tracks, [&](const auto& track) { return has(track.id); });
  const int track = with == song.tracks.end() ? engine::kMix : with->id;
  if (!has(track)) return menu;
  const auto* const effects = project::EffectsOf(song, track);
  const auto effect = std::ranges::find(*effects, id, &project::Effect::id);
  menu.addSectionHeader(effect->plugin.name);
  menu.addItem("Open Editor", session.playing(id), false,
               [&session, id] { session.ShowEditor(id); });
  menu.addItem("Bypass", true, !effect->on,
               [&session, id, on = !effect->on] { session.TurnEffect(id, on); });
  const auto loaded = session.engine().tracks().find(id);
  if (effect->hears != 0 ||
      (loaded != session.engine().tracks().end() && loaded->second.sidechain)) {
    juce::PopupMenu heard;
    const auto add = [&](const juce::String& name, int from) {
      heard.addItem(name, true, effect->hears == from,
                    [&session, id, from] { session.SetHears(id, from); });
    };
    add("None", 0);
    for (const int each : session.HeardFrom(track))
      add(project::Find(session.song(), each)->name, each);
    const auto* const now = project::Find(session.song(), effect->hears);
    menu.addSubMenu("Sidechain: " + (now ? now->name : juce::String("None")), heard);
  }
  menu.addSeparator();
  menu.addItem("Move Earlier", effect != effects->begin(), false,
               [&session, id] { session.MoveEffect(id, -1); });
  menu.addItem("Move Later", effect + 1 != effects->end(), false,
               [&session, id] { session.MoveEffect(id, 1); });
  menu.addSeparator();
  menu.addItem("Remove", [&session, id] { session.RemoveEffect(id); });
  return menu;
}

juce::PopupMenu ChainMenu(Session& session, int track) {
  const auto* const effects = project::EffectsOf(session.song(), track);
  auto adds = EffectsMenu(session, track);
  if (effects == nullptr || effects->empty()) return adds;
  juce::PopupMenu menu;
  menu.addSectionHeader("Effects");
  for (const auto& effect : *effects)
    menu.addSubMenu(effect.plugin.name + StateOf(session, effect), EffectMenu(session, effect.id));
  menu.addSeparator();
  menu.addSubMenu("Add Effect", std::move(adds));
  return menu;
}

}  // namespace studio
