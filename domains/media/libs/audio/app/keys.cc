#include "domains/media/libs/audio/app/keys.h"

#include <algorithm>
#include <utility>

namespace audio {
namespace {

using look::kGrid;

constexpr int kMargin = 2 * kGrid;
constexpr int kSide = 18 * kGrid;  // For the keys beside the piano.
constexpr int kKey = 5 * kGrid;
constexpr float kVelocity = 0.8f;

Sketch Turned(float turns) {
  return [=](juce::Graphics& g, juce::Rectangle<int> area) {
    look::DrawChevron(g, area.toFloat().getCentre(), turns);
  };
}

}  // namespace

Keys::Colours Keys::ColoursOf(const look::Theme& theme, bool black, bool held) {
  auto pale = theme.menu, dark = theme.ink;
  if (pale.getPerceivedBrightness() < dark.getPerceivedBrightness()) std::swap(pale, dark);
  if (theme.flat) pale = look::kSlate.ink, dark = look::kSlate.edge;  // Light or dark.
  if (held) return {theme.blue, theme.name};
  return black ? Colours{dark, pale} : Colours{pale, dark};
}

// The computer's keys are not left to JUCE's, which holds a note for ever if the octave
// changes under it.
class Keys::Piano final : public juce::MidiKeyboardComponent {
 public:
  explicit Piano(Keys& keys) : MidiKeyboardComponent(keys.held_, horizontalKeyboard), keys_(keys) {
    setComponentID("piano");
    setTitle("Piano");
    clearKeyMappings();
    setMidiChannel(kMouseChannel);
    setWantsKeyboardFocus(false);
    setMouseClickGrabsKeyboardFocus(false);
    setAvailableRange(kLowest, kHighest);
    setLowestVisibleKey(kLowest);
    setScrollButtonsVisible(false);
    setVelocity(kVelocity, true);
    setColour(whiteNoteColourId, ColoursOf(keys.backdrop_.theme(), true, false).key);  // Between.
    setColour(keySeparatorLineColourId, {});
    setColour(shadowColourId, {});
  }

 private:
  void drawWhiteNote(int note, juce::Graphics& g, juce::Rectangle<float> area, bool down, bool over,
                     juce::Colour, juce::Colour) override {
    DrawKey(g, note, area.reduced(0.5f, 0.0f), false, down, over);
  }
  void drawBlackNote(int note, juce::Graphics& g, juce::Rectangle<float> area, bool down, bool over,
                     juce::Colour) override {
    DrawKey(g, note, area, true, down, over);
  }

  void DrawKey(juce::Graphics& g, int note, juce::Rectangle<float> area, bool black, bool down,
               bool over) {
    const auto colours = ColoursOf(look::ThemeOf(*this), black, down);
    juce::Path shape;
    shape.addRoundedRectangle(area.getX(), area.getY(), area.getWidth(), area.getHeight(), 3.0f,
                              3.0f, false, false, true, true);
    g.setColour(over && !down ? colours.key.interpolatedWith(look::ThemeOf(*this).blue, 0.25f)
                              : colours.key);
    g.fillPath(shape);
    g.setColour(colours.name);
    g.setFont(look::Type());
    if (const int typed = note - keys_.octave_;
        keys_.types_ && typed >= 0 && typed < std::ssize(kTyped))
      g.drawText(juce::String::charToString(kTyped[static_cast<size_t>(typed)]).toUpperCase(),
                 // A W is wider than a black key.
                 area.withTrimmedBottom(4.0f).removeFromBottom(16.0f).expanded(4.0f, 0.0f),
                 juce::Justification::centred, false);
  }

  const Keys& keys_;
};

Keys::Keys(juce::MidiKeyboardState& held, look::Backdrop& backdrop, std::function<void()> settings,
           const juce::String& named)
    : held_(held),
      backdrop_(backdrop),
      panel_(backdrop, *this),
      look_(backdrop.theme()),
      piano_(std::make_unique<Piano>(*this)),
      lower_("octave down", "Octave down", Turned(0.25f), [this] { SetOctave(octave_ - 12); }),
      higher_("octave up", "Octave up", Turned(-0.25f), [this] { SetOctave(octave_ + 12); }),
      settings_("app settings", named, Words(named), std::move(settings)) {
  setLookAndFeel(&look_);
  addAndMakeVisible(*piano_);
  addAndMakeVisible(lower_);
  addAndMakeVisible(higher_);
  addChildComponent(settings_);
  settings_.setVisible(named.isNotEmpty());
  lower_.setConnectedEdges(juce::Button::ConnectedOnRight);
  higher_.setConnectedEdges(juce::Button::ConnectedOnLeft);
}

Keys::~Keys() { setLookAndFeel(nullptr); }

void Keys::SetOctave(int note) {
  constexpr int kMost = kHighest - 24;  // The last key typed is more than an octave above.
  octave_ = std::clamp(note, kLowest, kMost);
  piano_->repaint();
}

void Keys::Type(bool on) {
  if (std::exchange(types_, on) == on) return;
  LetGo();
  stepping_ = {};
  const auto hold = [&](char key) {
    if (is_down({key, 0, 0})) shortcuts_.insert(key);
  };
  if (on) std::ranges::for_each(kTyped, hold), hold(kDown), hold(kUp);
  piano_->repaint();
}

void Keys::LetGo() {
  for (auto& note : typed_)
    if (note) held_.noteOff(kTypedChannel, *std::exchange(note, std::nullopt), 0.0f);
}

bool Keys::keyPressed(const juce::KeyPress& key, juce::Component*) {
  if (!types_ || Typing()) return false;
  const auto is = [&](char name) {
    if (key != juce::KeyPress(name, key.getModifiers(), 0)) return false;
    if (!key.getModifiers().isAnyModifierKeyDown()) return true;
    shortcuts_.insert(name);
    return false;
  };
  return is(kDown) || is(kUp) || std::ranges::any_of(kTyped, is);
}

bool Keys::Down(char key) {
  if (is_down({key, 0, 0})) return !shortcuts_.contains(key);
  // Which says no as well while Ctrl is held.
  if (!juce::ModifierKeys::currentModifiers.isAnyModifierKeyDown()) shortcuts_.erase(key);
  return false;
}

bool Keys::keyStateChanged(bool, juce::Component*) {
  if (!types_) return false;
  if (Typing()) return LetGo(), false;
  bool used = false;
  for (const bool up : {false, true}) {
    const bool held = Down(up ? kUp : kDown);
    if (held == std::exchange(stepping_[up], held)) continue;
    used = true;
    if (held) SetOctave(octave_ + (up ? 12 : -12));
  }
  for (size_t i = 0; i < kTyped.size(); ++i) {
    auto& note = typed_[i];
    const bool down = Down(kTyped[i]);
    if (down == note.has_value()) continue;
    used = true;
    if (down) {
      note = octave_ + static_cast<int>(i);
      held_.noteOn(kTypedChannel, *note, kVelocity);
    } else {
      held_.noteOff(kTypedChannel, *std::exchange(note, std::nullopt), 0.0f);
    }
  }
  return used;
}

void Keys::resized() {
  // Its white keys, which are seven to an octave and one more.
  constexpr int kWhite = (kHighest - kLowest) / 12 * 7 + 1;
  if (backdrop_.theme().flat) {
    auto area = getLocalBounds().reduced(kGrid);
    higher_.setBounds(area.removeFromRight(4 * kGrid));
    lower_.setBounds(area.removeFromRight(4 * kGrid));
    piano_->setBounds(area.withTrimmedRight(kGrid));
    return piano_->setKeyWidth(static_cast<float>(piano_->getWidth()) / kWhite);
  }
  auto area = getLocalBounds().withTrimmedTop(kGrid).reduced(kMargin, 0).withTrimmedBottom(kMargin);
  auto side = area.removeFromRight(kSide);
  area.removeFromRight(kMargin);
  settings_.setBounds(side.removeFromTop(kKey));
  side = side.removeFromBottom(kKey);
  lower_.setBounds(side.removeFromLeft(kSide / 2 / kGrid * kGrid));
  higher_.setBounds(side);
  piano_->setBounds(area.reduced(kGrid));
  piano_->setKeyWidth(static_cast<float>(piano_->getWidth()) / kWhite);
}

void Keys::paint(juce::Graphics& g) {
  if (backdrop_.theme().flat) return g.fillAll(backdrop_.theme().panel);
  // The foot of something as tall as an editor, or the picture would not reach the sides.
  // Of rust, that is only its upper edge.
  const int above =
      backdrop_.pictured() ? getWidth() * 2 / 3 / kGrid * kGrid - getHeight() : 2 * kGrid;
  const auto whole = getLocalBounds().withHeight(above + getHeight());
  const auto piano = piano_->getBounds().translated(0, above);
  g.setOrigin(0, -above);
  panel_.Place(g, {whole, piano.expanded(kGrid), {}, {}, 0, piano});
}

}  // namespace audio
