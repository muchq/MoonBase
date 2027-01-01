#include "domains/media/apps/studio/heads.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <initializer_list>
#include <optional>
#include <utility>

#include "domains/media/apps/studio/field.h"
#include "domains/media/apps/studio/meter.h"
#include "domains/media/libs/engine/mix.h"

namespace studio {
namespace {

namespace look = audio::look;
using engine::Mix;
using look::kGrid;

// Leaves the right button to the track that it is on.
template <typename Base>
class LeftOnly : public Base {
 public:
  using Base::Base;
  void mouseDown(const juce::MouseEvent& event) override {
    if (!event.mods.isPopupMenu()) return Base::mouseDown(event);
    if (auto* const heads = this->template findParentComponentOfClass<Heads>())
      heads->mouseDown(event.getEventRelativeTo(heads));
  }
  void mouseDrag(const juce::MouseEvent& event) override {
    if (!event.mods.isPopupMenu()) Base::mouseDrag(event);
  }
  void mouseUp(const juce::MouseEvent& event) override {
    if (!event.mods.isPopupMenu()) Base::mouseUp(event);
  }
};

// A letter that lights up.
class Switch final : public LeftOnly<juce::Button> {
 public:
  Switch(const juce::String& id, const juce::String& title, std::function<void()> action)
      : LeftOnly(title) {
    setComponentID(id);
    setToggleable(true);
    setWantsKeyboardFocus(false);  // The keys may be playing notes.
    setTooltip(title);
    onClick = std::move(action);
  }

 private:
  void paintButton(juce::Graphics& g, bool highlighted, bool pressed) override {
    const auto& theme = look::ThemeOf(*this);
    const bool on = getToggleState();
    g.setColour(on ? theme.blue : pressed ? theme.key_down : theme.key);
    g.fillRoundedRectangle(getLocalBounds().toFloat(), 3.0f);
    g.setFont(look::Type());
    g.setColour(on ? theme.name : highlighted ? theme.ink : theme.muted);
    g.drawText(getButtonText().substring(0, 1), getLocalBounds(), juce::Justification::centred,
               false);
  }
};

// What a lane shows, and the menu of what else it could.
class Choice final : public juce::Button {
 public:
  explicit Choice(std::function<juce::PopupMenu()> menu) : Button("Lane") {
    setComponentID("lane");
    setWantsKeyboardFocus(false);  // The keys may be playing notes.
    onClick = [this, menu = std::move(menu)] {
      menu().showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this));
    };
  }

  void Show(const Name& name) {
    setTitle("Automation: " + (name.plugin.isEmpty() ? "" : name.plugin + " ") + name.name);
    if (std::exchange(shown_, name) != name) repaint();
  }

 private:
  void paintButton(juce::Graphics& g, bool highlighted, bool pressed) override {
    const auto& theme = look::ThemeOf(*this);
    g.setColour(pressed ? theme.key_down : theme.key);
    g.fillRoundedRectangle(getLocalBounds().toFloat(), 3.0f);
    auto area = getLocalBounds().reduced(kGrid, kGrid / 2);
    juce::Path arrow;
    const auto at = area.removeFromRight(kGrid).toFloat().withSizeKeepingCentre(8.0f, 5.0f);
    arrow.addTriangle(at.getTopLeft(), at.getTopRight(), {at.getCentreX(), at.getBottom()});
    g.setColour(highlighted ? theme.ink : theme.muted);
    g.fillPath(arrow);
    area.removeFromRight(kGrid / 2);
    g.setFont(look::Type());
    if (shown_.plugin.isNotEmpty()) {
      g.setColour(theme.muted);
      g.drawText(shown_.plugin, area.removeFromBottom(area.getHeight() / 2),
                 juce::Justification::centredLeft, true);
    }
    g.setColour(theme.ink);
    g.drawText(shown_.name, area, juce::Justification::centredLeft, true);
  }

  Name shown_;
};

// Slides from where it is, wherever it is pressed, as a jump could be loud.
class Fader final : public LeftOnly<juce::Slider> {
 public:
  Fader(const juce::String& id, const juce::String& title, juce::Range<double> range, double step,
        juce::String (*text)(double), juce::Component& shows)
      : LeftOnly(LinearHorizontal, NoTextBox) {
    setComponentID(id);
    setTitle(title);
    setTooltip(title);
    setRange(range, step);
    setDoubleClickReturnValue(true, 0.0);
    setSliderSnapsToMousePosition(false);
    setScrollWheelEnabled(false);                 // That is for the tracks.
    setWantsKeyboardFocus(false);                 // The keys may be playing notes.
    setPopupDisplayEnabled(true, false, &shows);  // What it is set to, during a drag.
    textFromValueFunction = text;
  }

  bool dragged() const { return from_.has_value(); }
  std::function<void()> on_moved = [] {};  // After a drag, unless it ends where it began.
  // Shows where `curve` has it if there is one, as that is then what moves it, or `set`.
  void Follow(const engine::Curve& curve, double tick, double set) {
    if (isEnabled() != curve.empty()) setEnabled(curve.empty());
    if (dragged() && isEnabled()) return;
    setValue(curve.empty() ? set : engine::ValueAt(curve, tick), juce::dontSendNotification);
  }
  // Up to here, on its own scale.
  void Light(double to) {
    const int light = XOf(to);
    if (std::exchange(light_, light) != light) repaint();
  }

 private:
  int XOf(double value) const { return juce::roundToInt(getPositionOfValue(value)); }
  void startedDragging() override { from_ = getValue(); }
  void stoppedDragging() override {
    const auto from = std::exchange(from_, {});
    if (isEnabled() && from != getValue()) on_moved();  // Or a curve has it now.
  }
  void resized() override {
    Slider::resized();
    // So that the thumb stays under the mouse.
    setMouseDragSensitivity(std::max(1, XOf(getMaximum()) - XOf(getMinimum())));
  }
  void paint(juce::Graphics& g) override {
    const auto& theme = look::ThemeOf(*this);
    const auto area = getLocalBounds().reduced(0, 5);
    g.setColour(theme.track);
    g.fillRoundedRectangle(area.toFloat(), 3.0f);
    g.setColour(theme.blue);
    if (light_ > XOf(getMinimum())) g.fillRoundedRectangle(area.withRight(light_).toFloat(), 3.0f);
    g.setColour(theme.muted);
    g.fillRect(area.withX(XOf(getDoubleClickReturnValue())).withWidth(1));
    g.setColour(isEnabled() ? theme.ink : theme.muted);
    g.fillRoundedRectangle(getLocalBounds().withX(XOf(getValue()) - 2).withWidth(4).toFloat(),
                           2.0f);
  }

  std::optional<double> from_;  // Where a drag began.
  int light_ = 0;
};

}  // namespace

class Heads::Head final : public juce::Component {
 public:
  Head(Session& session, Rows& rows, int track, juce::Component& all)
      : session_(session),
        rows_(rows),
        track_(track),
        automation_("automation", "Automation",
                    [this] {
                      if (rows_.open(track_))
                        rows_.Close(track_);
                      else
                        rows_.Open(session_.song(), track_);
                    }),
        mute_("mute", "Mute",
              [this] {
                const auto* const now = project::Find(session_.song(), track_);
                session_.Edit((now->mix.mute ? "Unmute " : "Mute ") + now->name,
                              [id = track_, on = !now->mix.mute](auto& song) {
                                if (auto* const each = project::Find(song, id)) each->mix.mute = on;
                              });
              }),
        solo_("solo", "Solo", [this] { session_.Solo(track_, !session_.soloed(track_)); }),
        volume_("volume", "Volume", {Mix::kQuietest, Mix::kLoudest}, 0.1, VolumeText, all),
        pan_("pan", "Pan", {-1.0, 1.0}, 0.01, PanText, all),
        lane_([this] { return LaneMenu(session_, rows_, track_); }) {
    setComponentID(track == engine::kMix ? juce::String("mix") : "track " + juce::String(track));
    setInterceptsMouseClicks(false, true);
    setFocusContainerType(FocusContainerType::focusContainer);
    volume_.setSkewFactorFromMidPoint(-12.0);
    for (juce::Component* const each :
         std::initializer_list<juce::Component*>{&automation_, &mute_, &solo_, &volume_, &pan_})
      addAndMakeVisible(*each);
    addChildComponent(lane_);
    addChildComponent(name_);  // Only while it is being typed.
    name_.setComponentID("name");
    name_.setFont(look::Type());
    name_.setBorderSize({0, 0, 0, 0});
    name_.onEditorShow = [this] { Settle(*name_.getCurrentTextEditor(), name_); };
    name_.onEditorHide = [this] { name_.setVisible(false); };
    name_.onTextChange = [this] {
      session_.Rename(track_, name_.getText());
      Refresh();
    };
    Connect(volume_, &Mix::volume, "Volume");
    Connect(pan_, &Mix::pan, "Pan");
  }

  int track() const { return track_; }
  float level() const { return meter_.decibels(); }
  void Rename() {
    name_.setVisible(true);
    name_.showEditor();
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
    const auto trouble = session_.Trouble(track_);
    const Shown shown{track.name,
                      trouble            ? "! " + project::PluginOf(session_.song(), *trouble)->name
                      : track.bus        ? juce::String("Bus")
                      : !of              ? juce::String("Out 1/2")
                      : track.instrument ? track.instrument->name
                                         : juce::String("No Instrument"),
                      trouble.has_value(),
                      track_ == session_.shown(),
                      track_ == session_.track(),
                      !of || session_.heard(track_),
                      track.mover,
                      row_};
    if (std::exchange(shown_, shown) != shown) repaint();
    setTitle(track.name);
    if (!name_.isBeingEdited())  // Or that would be lost.
      name_.setText(track.name, juce::dontSendNotification);
    setDescription(track.mover ? "Modulator" : "");
    for (juce::Component* const each :
         std::initializer_list<juce::Component*>{&mute_, &solo_, &volume_, &pan_})
      each->setVisible(!track.mover && (of || (each != &mute_ && each != &solo_)));
    mute_.setToggleState(track.mix.mute, juce::dontSendNotification);
    solo_.setToggleState(session_.soloed(track_), juce::dontSendNotification);
    automation_.setToggleState(rows_.open(track_), juce::dontSendNotification);
    lane_.setVisible(rows_.open(track_));
    lane_.Show(NameOf(session_, rows_.Shown(session_.song(), track_)));
    Follow();
  }

  void Tick(bool seen) {
    meter_.Take(track_ == engine::kMix ? session_.engine().TakePeak()
                                       : session_.engine().TakePeak(track_));
    if (!seen) return;
    volume_.Light(std::min<double>(level(), Mix::kLoudest));
    Follow();
  }

 private:
  struct Shown {
    juce::String name, plugin;
    bool off = false, chosen = false, plays = false, heard = false, mover = false;
    size_t row = 0;
    bool operator==(const Shown&) const = default;
  };

  void Follow() {
    const auto* const mix = project::MixOf(session_.song(), track_);
    if (mix == nullptr) return;
    const auto& curves = *project::MixCurvesOf(session_.song(), track_);
    const double at = session_.engine().position();
    volume_.Follow(curves.volume, at, mix->volume);
    pan_.Follow(curves.pan, at, mix->pan);
  }

  void Connect(Fader& fader, double Mix::*part, const juce::String& what) {
    fader.on_moved = [this, &fader, part, what] {
      session_.Edit("Change " + what, [id = track_, part, to = fader.getValue()](auto& song) {
        if (auto* const mix = project::MixOf(song, id)) mix->*part = to;
      });
    };
    fader.onValueChange = [this, &fader, part] {
      auto mix = *project::MixOf(session_.song(), track_);
      mix.*part = fader.getValue();
      session_.TryMix(track_, mix);
    };
    fader.onDragEnd = [this] { session_.StopTrying(); };
  }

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
    if (shown_.mover) {
      g.setColour(theme.muted);
      g.drawText(getDescription(), volume_.getBounds(), juce::Justification::centredLeft, true);
    }
    g.setColour(shown_.off ? theme.caps[0].brighter(0.5f) : theme.muted);
    g.drawText(shown_.plugin, instrument_, juce::Justification::centredLeft, true);
  }

  void resized() override {
    const auto all = getLocalBounds().withTrimmedLeft(kGrid / 2);
    lane_.setBounds(all.withTrimmedTop(kRow).reduced(kGrid, kGrid / 2));
    auto area = all.withHeight(kRow - 1).reduced(kGrid, 3);
    auto row = [&] { return area.removeFromTop(2 * kGrid); };
    auto top = row();
    solo_.setBounds(top.removeFromRight(2 * kGrid));
    top.removeFromRight(kGrid / 2);
    mute_.setBounds(top.removeFromRight(2 * kGrid));
    top.removeFromRight(kGrid / 2);
    automation_.setBounds(top.removeFromRight(2 * kGrid));
    name_.setBounds(top.withTrimmedRight(kGrid / 2));
    instrument_ = row();
    auto bottom = row();
    pan_.setBounds(bottom.removeFromRight(6 * kGrid));
    volume_.setBounds(bottom.withTrimmedRight(kGrid));
  }

  Session& session_;
  Rows& rows_;
  const int track_;
  size_t row_ = 0;
  Shown shown_;
  Meter meter_;
  Switch automation_, mute_, solo_;
  Fader volume_, pan_;
  Choice lane_;
  juce::Label name_;
  juce::Rectangle<int> instrument_;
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
    show(MenuOf(row < heads_.size() ? heads_[row]->track() : 0));
  else if (row == heads_.size())
    session_.AddTrack();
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

void AddTracks(juce::PopupMenu& menu, Session& session) {
  menu.addItem("Add MIDI Track", [&session] { session.AddTrack(); });
  menu.addItem("Add Bus", [&session] { session.AddBus(); });
}

juce::PopupMenu Heads::MenuOf(int id) {
  juce::PopupMenu menu;
  const auto* const track = project::Find(session_.song(), id);
  // It may go while the menu is open.
  const auto with_it = [this, id](auto action) {
    return [this, id, action] {
      if (project::Find(session_.song(), id) == nullptr) return;
      session_.Select(id);
      action();
    };
  };
  if (track != nullptr) {
    menu.addItem("Rename...", [this, id] { Rename(id); });
    if (!track->mover)
      menu.addItem("Group into New Bus", with_it([this] { session_.AddBus(Session::Feed::kOut); }));
    menu.addSeparator();
  }
  AddTracks(menu, session_);
  if (track != nullptr) {
    menu.addSeparator();
    menu.addItem("Delete Track", with_it([this] { session_.DeleteTrack(); }));
  }
  return menu;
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
