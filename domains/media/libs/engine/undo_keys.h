#ifndef DOMAINS_MEDIA_LIBS_ENGINE_UNDO_KEYS_H
#define DOMAINS_MEDIA_LIBS_ENGINE_UNDO_KEYS_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>

namespace engine {

// The keys for Undo and Redo, in the window of a plug-in. That has its own window inside this one,
// which gets the keys once the player has clicked there.
//
// On a Mac the plug-in is asked first, so it can have an undo of its own. X11 has no way to ask, so
// on Linux they never get to it.
class UndoKeys {
 public:
  // Of a window that is on the screen, and that must outlive this.
  UndoKeys(juce::Component& window, std::function<void(bool again)> on_undo);
  ~UndoKeys();

  // A key that the window hears of itself. Whether it was one of them.
  bool Take(const juce::KeyPress& key);

 private:
  class Grab;

  juce::Component& window_;
  const std::function<void(bool)> on_undo_;
  std::unique_ptr<Grab> grab_;
};

}  // namespace engine

#endif
