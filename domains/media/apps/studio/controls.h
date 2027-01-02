#ifndef DOMAINS_MEDIA_APPS_STUDIO_CONTROLS_H
#define DOMAINS_MEDIA_APPS_STUDIO_CONTROLS_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <optional>
#include <utility>
#include <vector>

#include "domains/media/apps/studio/session.h"
#include "domains/media/apps/studio/target.h"
#include "domains/media/libs/audio/ui/controls.h"
#include "domains/media/libs/audio/ui/look.h"
#include "domains/media/libs/engine/curve.h"
#include "domains/media/libs/engine/mix.h"

// What a track is mixed with, beside its clips or on its strip. None has the keyboard's keys, as
// those may be playing notes.
namespace studio {

// Of the track in `row`, so that neighbours differ.
inline juce::Colour ColourOf(const audio::look::Theme& theme, size_t row) {
  return theme.caps[row % theme.caps.size()];
}

// Shows tracks, and opens the menu of one at the right button, wherever on it that is.
class Tracks : public juce::Component {};

// In the middle of a key, in a square this wide. With a line of this width, or filled.
constexpr float kPicture = 11.0f, kLine = 1.25f;
audio::Sketch Drawn(std::function<void(juce::Path&, juce::Rectangle<float>)> shape,
                    float line = 0.0f);

// Leaves the right button to the tracks that it is on.
template <typename Base>
class LeftOnly : public Base {
 public:
  using Base::Base;
  void mouseDown(const juce::MouseEvent& event) override {
    left_ = !event.mods.isPopupMenu();
    if (left_) return Base::mouseDown(event);
    if (auto* const tracks = this->template findParentComponentOfClass<Tracks>())
      tracks->mouseDown(event.getEventRelativeTo(tracks));
  }
  void mouseDrag(const juce::MouseEvent& event) override {
    if (left_) Base::mouseDrag(event);
  }
  void mouseUp(const juce::MouseEvent& event) override {
    if (std::exchange(left_, false)) Base::mouseUp(event);
  }

 private:
  bool left_ = false;  // As it went down, since Ctrl makes it the right one on a Mac.
};

// A word, or its first letter, that lights up.
class Switch final : public LeftOnly<juce::Button> {
 public:
  Switch(const juce::String& id, const juce::String& title, std::function<void()> action,
         bool whole = false);

 private:
  void paintButton(juce::Graphics& g, bool highlighted, bool pressed) override;

  const bool whole_;
};

// What is chosen, and an arrow, as it opens a menu of what else could be.
class Choice final : public LeftOnly<juce::Button> {
 public:
  Choice(const juce::String& id, const juce::String& what, std::function<void(Choice&)> open);

  void Show(const Name& name);

 private:
  void paintButton(juce::Graphics& g, bool highlighted, bool pressed) override;

  Name shown_;
};

// The name of a track while it is being typed. It is hidden otherwise, or it would have the clicks.
class NameField final : public juce::Label {
 public:
  // Which must outlive this.
  NameField(Session& session, int track);
  void Open();
  // After a change in the song.
  void Refresh(const juce::String& name);
};

// What can be dragged, from where it is wherever it is pressed, as a jump could be loud.
class Turned : public LeftOnly<juce::Slider> {
 public:
  Turned(const juce::String& id, const juce::String& title, SliderStyle style,
         juce::Range<double> range, double step, juce::String (*text)(double),
         juce::Component& shows);

  bool dragged() const { return from_.has_value(); }
  std::function<void()> on_moved = [] {};  // After a drag, unless it ends where it began.
  // Shows where `curve` has it if there is one, as that is then what moves it, or `set`.
  void Follow(const engine::Curve& curve, double tick, double set);

 private:
  void startedDragging() override { from_ = getValue(); }
  void stoppedDragging() override;

  std::optional<double> from_;  // Where a drag began.
};

// Along its length, or up if it is taller than wide.
class Fader final : public Turned {
 public:
  Fader(const juce::String& id, const juce::String& title, SliderStyle style,
        juce::Range<double> range, double step, juce::String (*text)(double),
        juce::Component& shows);

  // Has it lit from its least up to here.
  void Light(double to);
  // What to write beside it, with how far down each is: those that there is room for.
  std::vector<std::pair<int, int>> Marks() const;

 private:
  int At(double value) const { return juce::roundToInt(getPositionOfValue(value)); }
  void resized() override;
  void paint(juce::Graphics& g) override;

  double light_;
};

// How much of a track goes to a bus, and the name of that. At its least, none does.
class SendKnob final : public Turned {
 public:
  SendKnob(Session& session, int track, int bus, juce::Component& shows);
  ~SendKnob() override;

  int bus() const { return bus_; }
  // After a change in the song.
  void Refresh();
  void Follow();
  void mouseDown(const juce::MouseEvent& event) override;
  juce::String getTooltip() override;
  std::function<void()> on_menu = [] {};  // At the right button.

 private:
  void paint(juce::Graphics& g) override;

  Session& session_;
  const int track_, bus_;
  juce::String name_;
};

// Mute, solo, volume and pan of a track, or the last two of engine::kMix.
struct MixControls {
  // `session` and `shows`, which has what they are set to during a drag, must outlive this.
  MixControls(Session& session, int track, juce::Slider::SliderStyle volume,
              juce::Component& shows);
  ~MixControls();

  // After a change in the song.
  void Refresh();
  // Where the curves have them by now.
  void Follow();

  Session& session;
  const int track;
  Switch mute, solo;
  Fader volume, pan;

 private:
  void Connect(Fader& fader, double engine::Mix::* part, const juce::String& what);
};

}  // namespace studio

#endif
