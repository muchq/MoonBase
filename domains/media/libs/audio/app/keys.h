#ifndef DOMAINS_MEDIA_LIBS_AUDIO_APP_KEYS_H
#define DOMAINS_MEDIA_LIBS_AUDIO_APP_KEYS_H

#include <juce_audio_utils/juce_audio_utils.h>

#include <algorithm>
#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string_view>

#include "domains/media/libs/audio/ui/backdrop.h"
#include "domains/media/libs/audio/ui/controls.h"

namespace audio {

// What goes under an editor in an app: a piano for the mouse, which the computer's keys play
// too, and the way to the settings.
class Keys final : public juce::Component, public juce::KeyListener {
 public:
  static constexpr int kHeight = 14 * look::kGrid;
  static constexpr int kLowest = 24, kHighest = 96;  // C to C, six octaves.
  // Of the computer's keys and of the mouse, in `held`.
  static constexpr int kTypedChannel = 1, kMouseChannel = 2;
  // From a C. The row above has the black ones.
  static constexpr std::string_view kTyped = "awsedftgyhujkolp;";
  static constexpr char kDown = 'z', kUp = 'x';

  // Of a key of the piano, and of its name on it.
  struct Colours {
    juce::Colour key, name;
  };
  static Colours ColoursOf(const look::Theme& theme, bool black, bool held);

  // `held` is what the piano plays and shows, and `named` is on the key for the settings.
  Keys(juce::MidiKeyboardState& held, look::Backdrop& backdrop, std::function<void()> settings,
       const juce::String& named = "Audio and MIDI");
  ~Keys() override;

  // Whether the computer's keys play notes. Without that they are free for other things.
  void Type(bool on);
  bool types() const { return types_; }

  int octave() const { return octave_; }  // The note that the first of kTyped plays.
  void SetOctave(int note);
  // Of what the computer's keys hold, as another window may get the rest of them.
  void LetGo();
  bool holding() const {  // Any of them.
    return std::ranges::any_of(typed_, [](const auto& note) { return note.has_value(); });
  }

  // For the window, so that it hears them wherever the focus is.
  using juce::Component::keyPressed;
  using juce::Component::keyStateChanged;
  bool keyPressed(const juce::KeyPress& key, juce::Component*) override;
  bool keyStateChanged(bool down, juce::Component*) override;

  std::function<bool(const juce::KeyPress&)> is_down = [](const juce::KeyPress& key) {
    return key.isCurrentlyDown();
  };
  std::function<juce::Component*()> focused = [] { return getCurrentlyFocusedComponent(); };

 private:
  class Piano;

  // Whether what has the focus takes letters itself.
  bool Typing() const { return dynamic_cast<juce::TextEditor*>(focused()) != nullptr; }

  // For the piano, and not as a shortcut.
  bool Down(char key);

  void paint(juce::Graphics& g) override;
  void resized() override;

  juce::MidiKeyboardState& held_;
  look::Backdrop& backdrop_;
  look::Panel panel_;
  look::LookAndFeel look_;
  std::unique_ptr<Piano> piano_;
  Key lower_, higher_, settings_;
  int octave_ = 48;
  bool types_ = true;
  // The keys that went down with Ctrl or such, or while they played nothing, until they are up.
  std::set<char> shortcuts_;
  std::array<bool, 2> stepping_{};                       // Whether kDown and kUp are held.
  std::array<std::optional<int>, kTyped.size()> typed_;  // The note each is holding.
};

}  // namespace audio

#endif
