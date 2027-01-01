#include "domains/media/apps/studio/devices.h"

#include <algorithm>
#include <initializer_list>
#include <utility>

#include "domains/media/apps/studio/routes.h"

namespace studio {
namespace {

namespace look = audio::look;
using look::kGrid;

constexpr int kInstrument = 18 * kGrid, kWidest = 15 * kGrid, kAdd = 12 * kGrid;
constexpr int kTargets = 18 * kGrid, kTurnOn = 10 * kGrid, kGap = kGrid / 2;
constexpr int kKeyHeight = 5 * kGrid;

}  // namespace

Devices::Devices(Session& session)
    : session_(session),
      instrument_(
          "instrument", [this] { return OpenEditor(session_, session_.track()); },
          [this](Device& key) { show(InstrumentMenu(session_, session_.track()), key); }),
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
      effects_.push_back(
          {id, std::make_unique<Device>(
                   "effect " + juce::String(id), [this, id] { return OpenEditor(session_, id); },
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
