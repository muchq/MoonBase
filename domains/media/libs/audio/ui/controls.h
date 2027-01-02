#ifndef DOMAINS_MEDIA_LIBS_AUDIO_UI_CONTROLS_H
#define DOMAINS_MEDIA_LIBS_AUDIO_UI_CONTROLS_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "domains/media/libs/audio/dsp/filter.h"
#include "domains/media/libs/audio/dsp/lfo.h"
#include "domains/media/libs/audio/dsp/oscillator.h"
#include "domains/media/libs/audio/ui/look.h"

// What goes on a card. Each control has a parameter's ID for its component ID.
namespace audio {

inline constexpr int kPad = look::kGrid;  // Inside a card.
inline constexpr int kTextRow = 3 * look::kGrid;
inline constexpr int kKnob = 7 * look::kGrid;
inline constexpr int kDepth = 2 * look::kGrid;
inline constexpr int kColumn = kDepth + kKnob + kDepth;
inline constexpr int kNarrow = 2 * look::kGrid + kKnob;  // For a knob that nothing moves.
inline constexpr int kControlHeight = kTextRow + kKnob + kTextRow;
inline constexpr int kSectionHeight = kPad + kTextRow + kControlHeight + kPad;

// How the editor shows the sources and routes that routing.h describes. Knobs
// have room for five: see Knob::resized.
struct SourceView {
  enum class Mark { kCircle, kPeak, kDiamond, kStar, kSquare };

  juce::String name;
  juce::Colour colour;
  juce::Colour text;  // The same colour, to read on a card.
  Mark mark;
  bool both_ways;    // Swings each way from where the knob is set.
  size_t index = 0;  // Its place in the list, and in RouteView's.
};
struct RouteView {
  juce::String id;
  juce::String name;
  bool octaves;  // Its depth is in octaves, and its control isn't.
  // By source: the depth parameters, and the depths a new route starts at.
  std::vector<juce::String> ids;
  std::vector<float> starts;
};

// Cut into the surface.
void DrawText(juce::Graphics& g, const look::Theme& theme, const juce::String& text,
              juce::Colour colour, juce::Rectangle<int> area, juce::Justification justification);

// A name, a control and its reading, stacked.
class Control : public juce::Component {
 public:
  explicit Control(juce::RangedAudioParameter& parameter)
      : Control(parameter, parameter.getName(32)) {}

  // Leaves the card's title out of the name: it is on the card already.
  void ShortenUnder(const juce::String& title) {
    if (label_.startsWith(title + " ")) label_ = label_.substring(title.length() + 1);
  }

  const juce::String& label() const { return label_; }

  // Grays it, and reads as `why`, when the sound doesn't use it. It still works, for
  // setting it first. Nothing brings it back.
  virtual void SetUnused(const juce::String& why);
  bool in_use() const { return unused_.isEmpty(); }

  void paint(juce::Graphics& g) final;

 protected:
  Control(juce::RangedAudioParameter& parameter, const juce::String& label)
      : parameter_(parameter), label_(label) {}

  virtual void DrawReading(juce::Graphics& g, juce::Rectangle<int> area);

  juce::Rectangle<int> Body() const { return getLocalBounds().reduced(0, kTextRow); }
  juce::RangedAudioParameter& parameter_;
  juce::String unused_;

 private:
  juce::String label_;
};

// How far one source moves one control: a small mark to drag up or down, with
// room above it that takes the mouse too.
class DepthDial final : public juce::Slider {
 public:
  // The views must outlive it.
  DepthDial(const SourceView& source, const RouteView& route,
            juce::RangedAudioParameter& parameter);

  // Underlined, as with a minus sign, when it moves the other way.
  void paint(juce::Graphics& g) override;

  juce::String Hint() const;
  void SetInUse(bool in_use);

  float depth() const { return static_cast<float>(getValue()); }
  const SourceView& source() const { return source_; }
  juce::RangedAudioParameter& parameter() const { return parameter_; }

 private:
  const SourceView& source_;
  const RouteView& route_;
  bool in_use_ = true;
  juce::RangedAudioParameter& parameter_;
  juce::SliderParameterAttachment attachment_;
};

class Knob final : public Control {
 public:
  // Called with what to tell the player, and with nothing once that is over.
  std::function<void(const juce::String&)> on_hint = [](const juce::String&) {};

  // The views must outlive it. Without a `route`, nothing can move it.
  Knob(juce::AudioProcessorValueTreeState& state, const juce::String& id,
       const std::vector<SourceView>& sources, const RouteView* route);
  ~Knob() override;

  juce::String id() const { return parameter_.getParameterID(); }
  bool routable() const { return route_ != nullptr; }

  // Starts a source moving this control, unless it already does.
  void Connect(const SourceView& source);

  // Lights the ring as somewhere `source` can go, brighter once it is `over`
  // it. Null puts it out.
  void Offer(const SourceView* source, bool over = false);

  // What it looks like: see look::Dial.
  void SetCap(juce::Colour cap) { slider_.cap = cap; }

  void SetUnused(const juce::String& why) override;

  juce::MouseCursor getMouseCursor() override;
  void resized() override;
  // The range each source covers, on rings inside the knob's own.
  void paintOverChildren(juce::Graphics& g) override;

 private:
  void DrawReading(juce::Graphics& g, juce::Rectangle<int> area) override;
  juce::Rectangle<int> Reading() const;
  // The reading opens to type a value in, and closes with what is there now or as it was.
  void Type();
  void TakeTyped();
  void StopTyping();
  bool typing() const { return typed_ != nullptr && typed_->getParentComponent() == this; }

  void mouseMove(const juce::MouseEvent& event) override;
  // From anywhere at all while something is being typed.
  void mouseDown(const juce::MouseEvent& event) override;
  void mouseUp(const juce::MouseEvent& event) override;
  // From the knob and its marks.
  void mouseEnter(const juce::MouseEvent& event) override;
  void mouseExit(const juce::MouseEvent& event) override;
  // Where on the knob's travel its value lands when moved by `depth`.
  float Position(float depth) const;

  look::Dial slider_;
  juce::SliderParameterAttachment attachment_;
  const RouteView* const route_;
  std::vector<std::unique_ptr<DepthDial>> depths_;
  std::optional<juce::Colour> offered_;
  std::unique_ptr<juce::TextEditor> typed_;  // Made when it is first wanted.
  juce::String shown_;                       // As it opened, whatever moves the knob meanwhile.
  bool over_reading_ = false;
};

// A source's name, to drag onto the knobs it should move.
class SourceHandle final : public juce::Component {
 public:
  // Called as it moves over the editor, and once more when let go.
  std::function<void(const SourceView&, const juce::MouseEvent&, bool dropped)> on_drag;
  std::function<void(const SourceView&, bool over)> on_hover;

  // The view must outlive it.
  explicit SourceHandle(const SourceView& source);

  const SourceView& source() const { return source_; }

  void paint(juce::Graphics& g) override;
  void mouseEnter(const juce::MouseEvent&) override { on_hover(source_, true); }
  void mouseExit(const juce::MouseEvent&) override { on_hover(source_, false); }
  void mouseDrag(const juce::MouseEvent& event) override { on_drag(source_, event, false); }
  void mouseUp(const juce::MouseEvent& event) override { on_drag(source_, event, true); }

 private:
  const SourceView& source_;
  const juce::SharedResourcePointer<look::Parts> parts_;
};

// Draws an option of a choice on its button, in the colour already set.
using Sketch = std::function<void(juce::Graphics&, juce::Rectangle<int>)>;

Sketch Cycles(Wave wave, float width, bool backwards = false);
Sketch Response(FilterType type);
Sketch Words(const juce::String& text);
Sketch Showing(const juce::String& text);  // Which may change later, and must outlive it.
Sketch Steps();
// A line at `level`, -1 to 1, for each place along it, 0 to 1.
Sketch Plot(std::function<float(float)> level);
// A few cycles of an LFO.
Sketch Swinging(LfoShape shape);
// One note sliding up to the next, joined to it or after a gap.
Sketch Slide(bool joined);

// A button that does one thing, with a picture on it, which is lit while its toggle state is on.
class Key final : public juce::Button {
 public:
  Key(const juce::String& id, const juce::String& title, Sketch picture,
      std::function<void()> action);

 private:
  void paintButton(juce::Graphics& g, bool highlighted, bool pressed) override;
  void PaintFlat(juce::Graphics& g, const look::Theme& theme, bool highlighted, bool pressed);

  const Sketch picture_;
  const juce::SharedResourcePointer<look::Parts> parts_;
};

// Opens it beside `key`, inside the editor.
void OpenMenu(juce::PopupMenu menu, Key& key);

// Buttons for a parameter's choices, side by side.
class Picker final : public Control {
 public:
  // Widths that suit what is on the buttons.
  static constexpr int kWide = 6 * look::kGrid;
  static constexpr int kNumber = 4 * look::kGrid;

  Picker(juce::RangedAudioParameter& parameter, int button_width, std::vector<Sketch> sketches);
  ~Picker() override;

  void resized() override;

 private:
  class Button;

  void Show(float value);

  const int button_width_;
  std::vector<std::unique_ptr<Button>> buttons_;
  juce::ParameterAttachment attachment_;
};

// A key with a picture of a parameter's choice, which opens a menu of them all.
class Dropdown final : public Control {
 public:
  static constexpr int kWidth = 9 * look::kGrid;

  Dropdown(juce::RangedAudioParameter& parameter, int width, std::vector<Sketch> sketches);
  ~Dropdown() override;

  juce::PopupMenu Menu();

  void SetUnused(const juce::String& why) override;

  void resized() override;

 private:
  const std::vector<Sketch> sketches_;
  size_t choice_ = 0;
  std::unique_ptr<Key> key_;
  juce::ParameterAttachment attachment_;
};

// A bar over a row of cards that opens and shuts it. Either way, it says what in there is on.
class Fold final : public juce::Button, public juce::Timer {
 public:
  static constexpr int kHeight = kPad + kTextRow + kPad;

  // `switches` are what each part is called, and the parameter that is on past halfway.
  using Switches = std::vector<std::pair<juce::String, juce::RangedAudioParameter*>>;
  Fold(const juce::String& id, const juce::String& title, const Switches& switches);

  // Called often, to follow what else can open it.
  std::function<void()> on_tick = [] {};
  void timerCallback() override { on_tick(); }
  // Open or shut, where a button is on or off.
  std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

 private:
  struct Part {
    juce::String name;
    bool on = false;
    std::unique_ptr<juce::ParameterAttachment> attachment;
  };
  void paintButton(juce::Graphics& g, bool highlighted, bool pressed) override;
  void Describe();

  const juce::String title_;
  std::vector<Part> parts_;
};

// A card of controls, under a title or the handle of the source they shape.
class Section final : public juce::Component {
 public:
  Section(const juce::String& title, std::unique_ptr<SourceHandle> handle,
          std::vector<std::unique_ptr<Control>> controls);

  // How many columns it covers.
  int span = 1;
  // Of a dot before its title, for what is in this colour elsewhere. None if clear.
  juce::Colour dot = {};

  // Puts these at the right of its title.
  void AddKeys(std::vector<std::unique_ptr<Key>> keys);

  // Puts these under its title, one below another.
  void AddHandles(std::vector<std::unique_ptr<SourceHandle>> handles);

  // Spreads its controls over a greater width.
  void Widen(int width);

  // Null under a title.
  const SourceHandle* handle() const { return handle_.get(); }

  void resized() override;
  void paint(juce::Graphics& g) override;

 private:
  const juce::String title_;
  const std::unique_ptr<SourceHandle> handle_;
  const std::vector<std::unique_ptr<Control>> controls_;
  std::vector<std::unique_ptr<Key>> keys_;
  std::vector<std::unique_ptr<SourceHandle>> handles_;
};

}  // namespace audio

#endif
