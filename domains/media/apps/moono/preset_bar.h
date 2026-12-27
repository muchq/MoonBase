#ifndef DOMAINS_MEDIA_APPS_MOONO_PRESET_BAR_H
#define DOMAINS_MEDIA_APPS_MOONO_PRESET_BAR_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>

#include "domains/media/apps/moono/look.h"
#include "domains/media/libs/audio/presets/presets.h"

namespace moono {

using audio::Preset;
using audio::Presets;

// The preset's name, which opens a menu of them all, with a step either way on
// each side and a key to save.
class PresetBar final : public juce::Component, private juce::Timer {
 public:
  static constexpr int kHeight = 5 * look::kGrid;

  explicit PresetBar(Presets& presets);
  ~PresetBar() override;

  juce::PopupMenu Menu();

  // Says whether the sound has changed since.
  void timerCallback() override { Refresh(); }

  std::function<void(const juce::String&)> on_hint = [](const juce::String&) {};

 private:
  class Key;

  void Refresh();
  void Load(const Preset& preset);
  void Step(int direction);
  void Save();
  // Types a name where it is shown.
  void AskName(bool rename);
  void TakeName();
  void StopNaming();
  void paint(juce::Graphics& g) override;

  Presets& presets_;
  std::unique_ptr<Key> back_, name_, on_, save_;
  juce::TextEditor typed_;
  bool renaming_ = false;
  juce::String taken_;  // Asked about once: the same name again replaces it.
  juce::SharedResourcePointer<look::Art> art_;
};

}  // namespace moono

#endif
