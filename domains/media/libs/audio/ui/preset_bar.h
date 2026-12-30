#ifndef DOMAINS_MEDIA_LIBS_AUDIO_UI_PRESET_BAR_H
#define DOMAINS_MEDIA_LIBS_AUDIO_UI_PRESET_BAR_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>

#include "domains/media/libs/audio/presets/presets.h"
#include "domains/media/libs/audio/ui/look.h"

namespace audio {

class Key;

// The preset's name, which opens a menu of them all, with a step either way on
// each side and a key to save. For a plug-in with something to randomize there are dice
// beside them too, with how far they go and a way back.
class PresetBar final : public juce::Component, private juce::Timer {
 public:
  static constexpr int kHeight = 5 * look::kGrid;

  explicit PresetBar(Presets& presets);
  ~PresetBar() override;

  // Where the name is.
  juce::Rectangle<int> Named() const;

  juce::PopupMenu Menu();
  juce::PopupMenu Amounts();

  // Says whether the sound has changed since.
  void timerCallback() override { Refresh(); }

  std::function<void(const juce::String&)> on_hint = [](const juce::String&) {};
  // What to say under the name until there is something else, or nothing.
  std::function<void(const juce::String&)> on_note = [](const juce::String&) {};

 private:
  void Refresh();
  void Load(const Preset& preset);
  void Step(int direction);
  void Save();
  void Randomize();
  void Undo();
  // Types a name where it is shown.
  void AskName(bool rename);
  void TakeName();
  void StopNaming();
  // `tried` is "save" or "rename".
  juce::String Failure(const char* tried, const juce::String& name) const;
  void paint(juce::Graphics& g) override;

  Presets& presets_;
  std::unique_ptr<Key> back_, name_, on_, save_;
  std::unique_ptr<Key> dice_, amount_, undo_;  // Null without anything to randomize.
  juce::TextEditor typed_;
  bool renaming_ = false;
  juce::String taken_;  // Asked about once: the same name again replaces it.
  juce::SharedResourcePointer<look::Parts> parts_;
};

}  // namespace audio

#endif
