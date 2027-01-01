#include "domains/media/apps/studio/devices.h"

#include <algorithm>
#include <initializer_list>
#include <utility>

#include "domains/media/apps/studio/choices.h"
#include "domains/media/apps/studio/routes.h"

namespace studio {
namespace {

namespace look = audio::look;
using look::kGrid;

constexpr int kArrow = 2 * kGrid;
constexpr int kInstrument = 18 * kGrid, kWidest = 15 * kGrid, kAdd = 12 * kGrid;
constexpr int kTargets = 18 * kGrid, kTurnOn = 10 * kGrid, kGap = kGrid / 2;
constexpr int kKeyHeight = 5 * kGrid;

}  // namespace

Device::Device(const juce::String& id, std::function<bool()> open,
               std::function<void(Device&)> menu)
    : Button("Device"), open_(std::move(open)), menu_(std::move(menu)) {
  setComponentID(id);
  setWantsKeyboardFocus(false);  // The keys may be playing notes.
}

void Device::Show(const juce::String& name, bool on, bool trouble) {
  const auto text = (trouble ? "! " : "") + name;
  if (std::exchange(text_, text) != text) repaint();
  setTitle(name + (trouble ? ", error" : ""));
  setTooltip(name);  // As there may be no room for all of it.
  setToggleState(on, juce::dontSendNotification);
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

void Device::paintButton(juce::Graphics& g, bool highlighted, bool pressed) {
  const auto& theme = look::ThemeOf(*this);
  const bool down = getToggleState() || pressed;
  look::Place(g, parts_->Key(theme, getWidth(), getHeight(), down), getLocalBounds());
  auto area = getLocalBounds().translated(0, down ? 1 : 0);
  g.setColour(highlighted ? theme.ink : theme.muted);
  look::DrawChevron(g, area.removeFromRight(kArrow).toFloat().getCentre().translated(-3.0f, 0.0f),
                    0.0f);
  g.setColour(getToggleState() ? theme.blue : highlighted ? theme.ink : theme.muted);
  g.setFont(look::Type());
  g.drawText(text_, area.withTrimmedLeft(kGrid), juce::Justification::centredLeft, true);
}

Devices::Devices(Session& session)
    : session_(session),
      instrument_(
          "instrument", [this] { return Open(session_.track()); },
          [this](Device& key) {
            show(session_.instrument() == nullptr ? Instruments() : InstrumentMenu(), key);
          }),
      add_("add", "Add Effect", audio::Words("Add Effect"), [this] { show(Adds(), add_); }),
      targets_("targets", "Targets", audio::Showing(moves_),
               [this] { show(TargetsMenu(session_, session_.track()), targets_); }),
      turn_on_("turn on", "Restart", audio::Words("Restart"), [this] { session_.TurnOn(); }) {
  setComponentID("devices");
  setFocusContainerType(FocusContainerType::focusContainer);
  for (juce::Component* const each :
       std::initializer_list<juce::Component*>{&instrument_, &add_, &targets_, &turn_on_})
    addAndMakeVisible(*each);
}

Devices::~Devices() = default;

bool Devices::Open(int plugin) {
  if (!session_.playing(plugin)) return false;
  session_.ShowEditor(plugin);
  return true;
}

void Devices::Refresh() {
  const int shown = session_.shown();
  const auto* const track = project::Find(session_.song(), shown);
  const juce::String name = shown == engine::kMix ? kMain : track ? track->name : juce::String();
  const auto status = session_.Status();
  if (std::pair(name, status) != std::pair(name_, status_)) repaint();
  name_ = name;
  status_ = status;
  setTitle(name + " Devices");
  turn_on_.setVisible(session_.off());

  const auto moves = TargetsOf(session_, shown);
  if (std::exchange(moves_, moves) != moves) targets_.repaint();
  targets_.setTitle(moves);

  static const std::vector<project::Effect> kNone;
  const auto* const effects = project::EffectsOf(session_.song(), shown);
  const auto& now = effects ? *effects : kNone;
  const bool same = std::ranges::equal(effects_, now, {}, &Each::id, &project::Effect::id);
  const bool plays = shown == 0 || (track != nullptr && !track->bus);  // Or the first would.
  if (!same) {
    effects_.clear();
    for (const auto& effect : now) {
      const int id = effect.id;
      effects_.push_back({id, std::make_unique<Device>(
                                  "effect " + juce::String(id), [this, id] { return Open(id); },
                                  [this, id](Device& key) { show(MenuOf(id), key); })});
      addAndMakeVisible(*effects_.back().key);
    }
  }
  if (!same || instrument_.isVisible() != plays || targets_.isVisible() != moves.isNotEmpty()) {
    instrument_.setVisible(plays);
    targets_.setVisible(moves.isNotEmpty());
    resized();
  }
  if (plays) {
    const auto* const plugin = session_.instrument();
    instrument_.Show(plugin ? plugin->name : juce::String("No Instrument"), plugin != nullptr,
                     plugin && session_.TroubleWith(shown).isNotEmpty());
  }
  for (size_t i = 0; i < now.size(); ++i)
    effects_[i].key->Show(now[i].plugin.name, now[i].on,
                          now[i].on && session_.TroubleWith(now[i].id).isNotEmpty());
  add_.setEnabled(effects != nullptr);
}

juce::PopupMenu Devices::Instruments() {
  juce::PopupMenu menu;
  const auto* const now = session_.instrument();
  const auto add = [&](const juce::Array<juce::PluginDescription>& plugins) {
    AddPlugins(
        menu, plugins,
        [&](const auto& plugin) { return now && now->SameAs(project::Describe(plugin)); },
        [this](const auto& plugin) { session_.SetInstrument(plugin); });
  };
  add(session_.Instruments());
  if (const auto* const track = project::Find(session_.song(), session_.track());
      track && track->mover) {
    menu.addSeparator();
    add(session_.Others());
  }
  if (menu.getNumItems() == 0) menu.addItem(session_.NoInstruments(), false, false, nullptr);
  return menu;
}

juce::PopupMenu Devices::InstrumentMenu() {
  juce::PopupMenu menu;
  if (const auto* const now = session_.instrument()) menu.addSectionHeader(now->name);
  menu.addItem("Open Editor", session_.playing(), false, [this] { session_.ShowEditor(); });
  menu.addSubMenu("Replace", Instruments());
  return menu;
}

juce::PopupMenu Devices::MenuOf(int id) {
  juce::PopupMenu menu;
  const auto* const effects = project::EffectsOf(session_.song(), session_.shown());
  if (effects == nullptr) return menu;
  const auto effect = std::ranges::find(*effects, id, &project::Effect::id);
  if (effect == effects->end()) return menu;
  menu.addSectionHeader(effect->plugin.name);
  menu.addItem("Open Editor", session_.playing(id), false, [this, id] { session_.ShowEditor(id); });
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
    add("None", 0);
    for (const int each : session_.HeardFrom(session_.shown()))
      add(project::Find(session_.song(), each)->name, each);
    const auto* const now = project::Find(session_.song(), effect->hears);
    menu.addSubMenu("Sidechain: " + (now ? now->name : juce::String("None")), heard);
  }
  menu.addSeparator();
  menu.addItem("Move Left", effect != effects->begin(), false,
               [this, id] { session_.MoveEffect(id, -1); });
  menu.addItem("Move Right", effect + 1 != effects->end(), false,
               [this, id] { session_.MoveEffect(id, 1); });
  menu.addSeparator();
  menu.addItem("Remove", [this, id] { session_.RemoveEffect(id); });
  return menu;
}

juce::PopupMenu Devices::Adds() {
  juce::PopupMenu menu;
  if (const auto* const its = project::Find(session_.song(), session_.shown()); its && its->mover) {
    menu.addItem("Not available on modulator tracks", false, false, nullptr);
    return menu;
  }
  AddPlugins(
      menu, session_.Effects(), [](const auto&) { return false; },
      [this](const auto& plugin) { session_.AddEffect(session_.shown(), plugin); });
  if (menu.getNumItems() == 0) menu.addItem("No effects found", false, false, nullptr);
  return menu;
}

std::unique_ptr<juce::AccessibilityHandler> Devices::createAccessibilityHandler() {
  return std::make_unique<juce::AccessibilityHandler>(*this, juce::AccessibilityRole::group);
}

void Devices::paint(juce::Graphics& g) {
  const auto& theme = look::ThemeOf(*this);
  g.setFont(look::Type());
  auto area = words_;
  g.setColour(theme.ink);
  const int name = juce::GlyphArrangement::getStringWidthInt(look::Type(), name_) + 2 * kGrid;
  g.drawText(name_,
             area.removeFromLeft(std::min(name, area.getWidth() / 2)).withTrimmedRight(kGrid),
             juce::Justification::centredLeft, true);
  g.setColour(theme.muted);
  g.drawText(status_, area, juce::Justification::centredLeft, true);
}

void Devices::resized() {
  auto area = getLocalBounds();
  auto row = area.removeFromBottom(kKeyHeight);
  turn_on_.setBounds(area.removeFromRight(kTurnOn).withTrimmedBottom(kGap));
  words_ = area.withTrimmedRight(kGrid);
  if (targets_.isVisible()) {
    targets_.setBounds(row.removeFromRight(kTargets));
    row.removeFromRight(kGrid);
  }
  if (instrument_.isVisible())
    instrument_.setBounds(row.removeFromLeft(kInstrument).withTrimmedRight(kGap));
  if (!effects_.empty()) {
    const int room = (row.getWidth() - kAdd) / static_cast<int>(effects_.size());
    for (const auto& each : effects_)
      each.key->setBounds(row.removeFromLeft(std::min(room, kWidest)).withTrimmedRight(kGap));
  }
  add_.setBounds(row.removeFromLeft(kAdd));
}

}  // namespace studio
