#include "domains/media/apps/studio/heads.h"

#include <algorithm>
#include <initializer_list>
#include <utility>

#include "domains/media/apps/studio/controls.h"
#include "domains/media/apps/studio/meter.h"
#include "domains/media/apps/studio/routes.h"
#include "domains/media/apps/studio/slots.h"
#include "domains/media/libs/engine/mix.h"

namespace studio {
namespace {

namespace look = audio::look;
using engine::Mix;
using look::kGrid;

}  // namespace

class Heads::Head final : public juce::Component {
 public:
  Head(Session& session, Rows& rows, int track, Heads& all)
      : all_(all),
        session_(session),
        rows_(rows),
        track_(track),
        instrument_(
            "instrument",
            [this] {
              Choose();
              return OpenEditor(session_, track_);
            },
            [this](Device& slot) {
              Choose();
              all_.show(InstrumentMenu(session_, track_), &slot);
            },
            true),
        effects_(
            "effects", [] { return false; },
            [this](Device& slot) {
              Choose();
              all_.show(ChainMenu(session_, track_), &slot);
            },
            true),
        targets_(
            "targets", [] { return false; },
            [this](Device& slot) {
              Choose();
              all_.show(TargetsMenu(session_, track_), &slot);
            },
            true),
        automation_("automation", "Automation",
                    [this] {
                      if (rows_.open(track_))
                        rows_.Close(track_);
                      else
                        rows_.Open(session_.song(), track_);
                    }),
        mix_(session, track, juce::Slider::LinearHorizontal, all),
        lane_("lane", "Automation",
              [this](Choice& from) {
                LaneMenu(session_, rows_, track_)
                    .showMenuAsync(juce::PopupMenu::Options().withTargetComponent(from));
              }),
        name_(session, track) {
    setComponentID(track == engine::kMix ? juce::String("mix") : "track " + juce::String(track));
    setInterceptsMouseClicks(false, true);
    setFocusContainerType(FocusContainerType::focusContainer);
    for (juce::Component* const each :
         std::initializer_list<juce::Component*>{&instrument_, &effects_, &targets_, &automation_,
                                                 &mix_.mute, &mix_.solo, &mix_.volume, &mix_.pan})
      addAndMakeVisible(*each);
    addChildComponent(lane_);
    addChildComponent(name_);
  }

  int track() const { return track_; }
  float level() const { return meter_.decibels(); }
  void Rename() { name_.Open(); }
  // What could play it, if there is anything.
  void Offer() {
    if (!session_.Instruments().isEmpty())
      all_.show(InstrumentsMenu(session_, track_), &instrument_);
  }
  // Whether it is where the name is, from the top of this.
  bool OnName(juce::Point<int> at) const { return name_.getBounds().contains(at); }

  // In `row`. Without a track, it is of all of them together.
  void Refresh(size_t row) {
    row_ = row;
    Refresh();
  }
  void Refresh() {
    const auto* const of = project::Find(session_.song(), track_);
    static const project::Track kAll{.name = kMain, .instrument = {}, .id = engine::kMix};
    const auto& track = of == nullptr ? kAll : *of;
    const Shown shown{track.name,
                      track.bus ? "Bus"
                      : !of     ? "Out 1/2"
                                : "",
                      track_ == session_.shown(),
                      track_ == session_.track(),
                      !of || session_.heard(track_),
                      track.mover,
                      row_};
    if (std::exchange(shown_, shown) != shown) repaint();
    instrument_.setVisible(of && !track.bus);
    track.instrument
        ? instrument_.Show(track.instrument->name, true, session_.TroubleWith(track_).isNotEmpty())
        : instrument_.ShowEmpty("+ Instrument");
    RefreshEffects(track.mover);
    targets_.setVisible(track.mover);
    targets_.Show(TargetsOf(session_, track_), true, false);
    setTitle(track.name);
    name_.Refresh(track.name);
    setDescription(track.mover ? "Modulator" : "");
    mix_.Refresh();
    automation_.setToggleState(rows_.open(track_), juce::dontSendNotification);
    lane_.setVisible(rows_.open(track_));
    lane_.Show(NameOf(session_, rows_.Shown(session_.song(), track_)));
  }

  void Tick(bool seen) {
    meter_.Take(track_ == engine::kMix ? session_.engine().TakePeak()
                                       : session_.engine().TakePeak(track_));
    if (!seen) return;
    mix_.volume.Light(std::min<double>(level(), Mix::kLoudest));
    mix_.Follow();
  }

 private:
  struct Shown {
    juce::String name, kind;
    bool chosen = false, plays = false, heard = false, mover = false;
    size_t row = 0;
    bool operator==(const Shown&) const = default;
  };

  std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override {
    return std::make_unique<juce::AccessibilityHandler>(*this, juce::AccessibilityRole::group);
  }
  void paint(juce::Graphics& g) override {
    const auto& theme = look::ThemeOf(*this);
    auto area = getLocalBounds().withTrimmedBottom(1);
    g.setColour(shown_.chosen  ? theme.card
                : shown_.plays ? theme.card.darker(0.25f)  // For the keys.
                               : theme.card.darker(0.5f));
    g.fillRect(area);
    g.setColour(track_ == engine::kMix ? theme.muted : ColourOf(theme, shown_.row));
    g.fillRect(area.removeFromLeft(kGrid / 2));
    g.setFont(look::Type());
    g.setColour(!shown_.heard   ? theme.muted.withAlpha(0.5f)
                : shown_.chosen ? theme.ink
                                : theme.muted);
    if (!name_.isVisible())
      g.drawText(shown_.name, name_.getBounds(), juce::Justification::centredLeft, true);
    g.setColour(theme.muted);
    if (!instrument_.isVisible())
      g.drawText(shown_.kind, instrument_.getBounds(), juce::Justification::centredLeft, true);
  }

  void resized() override {
    const auto all = getLocalBounds().withTrimmedLeft(kGrid / 2);
    lane_.setBounds(all.withTrimmedTop(kRow).reduced(kGrid, kGrid / 2));
    auto area = all.withHeight(kRow - 1).reduced(kGrid, 3);
    auto row = [&] { return area.removeFromTop(2 * kGrid); };
    auto top = row();
    mix_.solo.setBounds(top.removeFromRight(2 * kGrid));
    top.removeFromRight(kGrid / 2);
    mix_.mute.setBounds(top.removeFromRight(2 * kGrid));
    top.removeFromRight(kGrid / 2);
    automation_.setBounds(top.removeFromRight(2 * kGrid));
    name_.setBounds(top.withTrimmedRight(kGrid / 2));
    auto plugins = row();
    effects_.setBounds(plugins.removeFromRight(7 * kGrid));
    instrument_.setBounds(plugins.withTrimmedRight(kGrid / 2));
    auto bottom = row();
    targets_.setBounds(bottom);
    mix_.pan.setBounds(bottom.removeFromRight(6 * kGrid));
    mix_.volume.setBounds(bottom.withTrimmedRight(kGrid));
  }

  void Choose() {
    all_.on_choose();
    session_.Select(track_);
  }
  // How many, as there is room for little else, and which under the mouse.
  void RefreshEffects(bool mover) {
    const auto& all = *project::EffectsOf(session_.song(), track_);
    effects_.setVisible(!mover || !all.empty());  // It may have had them before.
    if (all.empty()) return effects_.ShowEmpty("+ FX");
    bool on = false, trouble = false;
    juce::StringArray names;
    for (const auto& effect : all) {
      const bool lost = effect.on && session_.TroubleWith(effect.id).isNotEmpty();
      on |= effect.on;
      trouble |= lost;
      names.add(effect.plugin.name + (lost ? " (error)" : effect.on ? "" : " (bypassed)"));
    }
    effects_.Show("FX " + juce::String(static_cast<int>(all.size())), on, trouble);
    effects_.setTooltip(names.joinIntoString(", "));
  }

  Heads& all_;
  Session& session_;
  Rows& rows_;
  const int track_;
  size_t row_ = 0;
  Shown shown_;
  Meter meter_;
  Device instrument_, effects_, targets_;
  Switch automation_;
  MixControls mix_;
  Choice lane_;
  NameField name_;
};

Heads::Heads(Session& session, Rows& rows) : session_(session), rows_(rows) {
  setComponentID("heads");
  setOpaque(true);
}

Heads::~Heads() = default;

void Heads::Refresh() {
  auto last = std::exchange(heads_, {});
  if (const int song = session_.songs(); std::exchange(song_, song) != song) last.clear();
  const auto add = [&](int id) {
    const auto there = std::ranges::find_if(
        last, [&](const auto& head) { return head != nullptr && head->track() == id; });
    auto head = there == last.end() ? std::make_unique<Head>(session_, rows_, id, *this)
                                    : std::move(*there);
    addAndMakeVisible(*head);
    head->Refresh(heads_.size());
    heads_.push_back(std::move(head));
  };
  for (const auto& track : session_.song().tracks) add(track.id);
  add(engine::kMix);
  Scroll(down_);
}

void Heads::Tick(bool seen) {
  for (const auto& head : heads_) head->Tick(seen);
}

void Heads::Scroll(int down) {
  down_ = down;
  int top = -down_;
  for (const auto& head : heads_) {
    const int height = rows_.HeightOf(head->track());
    head->setBounds(0, std::exchange(top, top + height), getWidth(), height);
  }
  if (std::exchange(bottom_, top) != top) repaint();  // As where one is added has moved.
}

float Heads::level(int track) const {
  const auto head =
      std::ranges::find_if(heads_, [&](const auto& each) { return each->track() == track; });
  return head == heads_.end() ? Meter::kQuietest : (*head)->level();
}

void Heads::mouseDown(const juce::MouseEvent& event) {
  const auto row = rows_.At(session_.song(), event.y + down_);
  if (row > heads_.size()) return;
  on_choose();
  if (row < heads_.size()) session_.Select(heads_[row]->track());
  if (event.mods.isPopupMenu())
    show(MenuOf(row < heads_.size() ? heads_[row]->track() : 0), nullptr);
  else if (row == heads_.size()) {
    session_.AddTrack();
    for (const auto& head : heads_)
      if (head->track() == session_.track()) head->Offer();
  }
}

void Heads::mouseDoubleClick(const juce::MouseEvent& event) {
  const auto row = rows_.At(session_.song(), event.y + down_);
  if (!event.mods.isPopupMenu() && row < heads_.size() &&
      heads_[row]->OnName(event.getPosition() - heads_[row]->getPosition()))
    Rename(heads_[row]->track());
}

void Heads::Rename(int track) {
  if (project::Find(session_.song(), track) == nullptr) return;
  const auto head =
      std::ranges::find_if(heads_, [&](const auto& each) { return each->track() == track; });
  if (head != heads_.end()) (*head)->Rename();
}

juce::PopupMenu Heads::MenuOf(int track) {
  return TrackMenu(session_, track, [this, track] { Rename(track); });
}

void Heads::paint(juce::Graphics& g) {
  const auto& theme = look::ThemeOf(*this);
  g.fillAll(theme.well);
  g.setFont(look::Type());
  g.setColour(theme.muted);
  g.drawText("+ Add Track", juce::Rectangle(0, bottom_, getWidth(), kRow).reduced(kGrid),
             juce::Justification::centredLeft, true);
}

}  // namespace studio
