#include "domains/media/apps/studio/heads.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <initializer_list>
#include <optional>
#include <utility>

#include "domains/media/apps/studio/meter.h"
#include "domains/media/libs/engine/mix.h"

namespace studio {
namespace {

namespace look = audio::look;
using engine::Mix;
using look::kGrid;

juce::String VolumeText(double decibels) {
  if (decibels <= Mix::kQuietest) return "Silent";
  return (decibels > 0 ? "+" : "") + juce::String(decibels, 1) + " dB";
}

juce::String PanText(double pan) {
  const int percent = juce::roundToInt(100 * std::abs(pan));
  if (percent == 0) return "Centre";
  return juce::String(percent) + (pan < 0 ? "% left" : "% right");
}

// A letter that lights up.
class Switch final : public juce::Button {
 public:
  Switch(const juce::String& id, const juce::String& title, std::function<void()> action)
      : Button(title) {
    setComponentID(id);
    setToggleable(true);
    setWantsKeyboardFocus(false);  // The keys may be playing notes.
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

// Slides from where it is, wherever it is pressed, as a jump could be loud.
class Fader final : public juce::Slider {
 public:
  Fader(const juce::String& id, const juce::String& title, juce::Range<double> range, double step,
        juce::String (*text)(double), juce::Component& shows)
      : Slider(LinearHorizontal, NoTextBox) {
    setComponentID(id);
    setTitle(title);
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
  // Up to here, on its own scale.
  void Light(double to) {
    const int light = XOf(to);
    if (std::exchange(light_, light) != light) repaint();
  }

 private:
  int XOf(double value) const { return juce::roundToInt(getPositionOfValue(value)); }
  void startedDragging() override { from_ = getValue(); }
  void stoppedDragging() override {
    if (*std::exchange(from_, {}) != getValue()) on_moved();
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
    g.setColour(theme.ink);
    g.fillRoundedRectangle(getLocalBounds().withX(XOf(getValue()) - 2).withWidth(4).toFloat(),
                           2.0f);
  }

  std::optional<double> from_;  // Where a drag began.
  int light_ = 0;
};

}  // namespace

class Heads::Head final : public juce::Component {
 public:
  Head(Session& session, int track, juce::Component& all)
      : session_(session),
        track_(track),
        mute_("mute", "Mute",
              [this] {
                const auto* const now = project::Find(session_.song(), track_);
                session_.Edit((now->mix.mute ? "unmuting " : "muting ") + now->name,
                              [id = track_, on = !now->mix.mute](auto& song) {
                                if (auto* const each = project::Find(song, id)) each->mix.mute = on;
                              });
              }),
        solo_("solo", "Solo", [this] { session_.Solo(track_, !session_.soloed(track_)); }),
        volume_("volume", "Volume", {Mix::kQuietest, Mix::kLoudest}, 0.1, VolumeText, all),
        pan_("pan", "Pan", {-1.0, 1.0}, 0.01, PanText, all) {
    setComponentID("track " + juce::String(track));
    setInterceptsMouseClicks(false, true);
    setFocusContainerType(FocusContainerType::focusContainer);
    volume_.setSkewFactorFromMidPoint(-12.0);
    for (juce::Component* const each :
         std::initializer_list<juce::Component*>{&mute_, &solo_, &volume_, &pan_})
      addAndMakeVisible(*each);
    Connect(volume_, &Mix::volume, "the volume");
    Connect(pan_, &Mix::pan, "the pan");
  }

  int track() const { return track_; }
  float level() const { return meter_.decibels(); }

  void Refresh(const project::Track& track, size_t row) {
    const auto trouble = session_.Trouble(track_);
    const Shown shown{track.name,
                      trouble     ? project::PluginOf(session_.song(), *trouble)->name + " is off"
                      : track.bus ? juce::String("Bus")
                      : track.instrument ? track.instrument->name
                                         : juce::String("No instrument"),
                      trouble.has_value(),
                      track_ == session_.track(),
                      session_.heard(track_),
                      row};
    if (std::exchange(shown_, shown) != shown) repaint();
    setTitle(track.name);
    mute_.setToggleState(track.mix.mute, juce::dontSendNotification);
    solo_.setToggleState(session_.soloed(track_), juce::dontSendNotification);
    if (!volume_.dragged()) volume_.setValue(track.mix.volume, juce::dontSendNotification);
    if (!pan_.dragged()) pan_.setValue(track.mix.pan, juce::dontSendNotification);
  }

  void Tick(bool seen) {
    meter_.Take(session_.engine().TakePeak(track_));
    if (seen) volume_.Light(std::min<double>(level(), Mix::kLoudest));
  }

 private:
  struct Shown {
    juce::String name, plugin;
    bool off = false, chosen = false, heard = false;
    size_t row = 0;
    bool operator==(const Shown&) const = default;
  };

  void Connect(Fader& fader, double Mix::*part, const juce::String& what) {
    fader.on_moved = [this, &fader, part, what] {
      session_.Edit("changing " + what, [id = track_, part, to = fader.getValue()](auto& song) {
        if (auto* const each = project::Find(song, id)) each->mix.*part = to;
      });
    };
    fader.onValueChange = [this, &fader, part] {
      auto mix = project::Find(session_.song(), track_)->mix;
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
    g.setColour(shown_.chosen ? theme.card : theme.card.darker(0.5f));
    g.fillRect(area);
    g.setColour(ColourOf(theme, shown_.row));
    g.fillRect(area.removeFromLeft(kGrid / 2));
    g.setFont(look::Type());
    g.setColour(!shown_.heard   ? theme.muted.withAlpha(0.5f)
                : shown_.chosen ? theme.ink
                                : theme.muted);
    g.drawText(shown_.name, name_, juce::Justification::centredLeft, true);
    g.setColour(shown_.off ? theme.caps[0].brighter(0.5f) : theme.muted);
    g.drawText(shown_.plugin, instrument_, juce::Justification::centredLeft, true);
  }

  void resized() override {
    auto area = getLocalBounds().withTrimmedBottom(1).withTrimmedLeft(kGrid / 2).reduced(kGrid, 3);
    auto row = [&] { return area.removeFromTop(2 * kGrid); };
    auto top = row();
    solo_.setBounds(top.removeFromRight(2 * kGrid));
    top.removeFromRight(kGrid / 2);
    mute_.setBounds(top.removeFromRight(2 * kGrid));
    name_ = top.withTrimmedRight(kGrid / 2);
    instrument_ = row();
    auto bottom = row();
    pan_.setBounds(bottom.removeFromRight(6 * kGrid));
    volume_.setBounds(bottom.withTrimmedRight(kGrid));
  }

  Session& session_;
  const int track_;
  Shown shown_;
  Meter meter_;
  Switch mute_, solo_;
  Fader volume_, pan_;
  juce::Rectangle<int> name_, instrument_;
};

Heads::Heads(Session& session) : session_(session) {
  setComponentID("heads");
  setOpaque(true);
}

Heads::~Heads() = default;

void Heads::Refresh() {
  auto last = std::exchange(heads_, {});
  if (const int song = session_.songs(); std::exchange(song_, song) != song) last.clear();
  for (const auto& track : session_.song().tracks) {
    const auto there = std::ranges::find_if(
        last, [&](const auto& head) { return head != nullptr && head->track() == track.id; });
    auto head =
        there == last.end() ? std::make_unique<Head>(session_, track.id, *this) : std::move(*there);
    addAndMakeVisible(*head);
    head->Refresh(track, heads_.size());
    heads_.push_back(std::move(head));
  }
  if (heads_.size() != last.size()) repaint();  // As where one is added has moved.
  Scroll(down_);
}

void Heads::Tick(bool seen) {
  for (const auto& head : heads_) head->Tick(seen);
}

void Heads::Scroll(int down) {
  if (std::exchange(down_, down) != down) repaint();
  for (size_t i = 0; i < heads_.size(); ++i)
    heads_[i]->setBounds(0, static_cast<int>(i) * kRow - down_, getWidth(), kRow);
}

float Heads::level(int track) const {
  const auto head =
      std::ranges::find_if(heads_, [&](const auto& each) { return each->track() == track; });
  return head == heads_.end() ? Meter::kQuietest : (*head)->level();
}

void Heads::mouseDown(const juce::MouseEvent& event) {
  const auto row = static_cast<size_t>((event.y + down_) / kRow);
  if (row > heads_.size()) return;
  on_choose();
  if (row < heads_.size()) return session_.Select(heads_[row]->track());
  session_.AddTrack();
}

void Heads::paint(juce::Graphics& g) {
  const auto& theme = look::ThemeOf(*this);
  g.fillAll(theme.well);
  g.setFont(look::Type());
  g.setColour(theme.muted);
  g.drawText("+ Add a track",
             juce::Rectangle(0, static_cast<int>(heads_.size()) * kRow - down_, getWidth(), kRow)
                 .reduced(kGrid),
             juce::Justification::centredLeft, true);
}

}  // namespace studio
