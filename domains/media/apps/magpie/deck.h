#ifndef DOMAINS_MEDIA_APPS_MAGPIE_DECK_H
#define DOMAINS_MEDIA_APPS_MAGPIE_DECK_H

#include <juce_core/juce_core.h>

#include <atomic>
#include <memory>

#include "domains/media/apps/magpie/handoff.h"
#include "domains/media/apps/magpie/recording.h"
#include "domains/media/libs/audio/presets/presets.h"

namespace magpie {

// Which recording is played: the player's own, which is attached to the sound, or without one the
// shiny thing. It follows the project and the presets, on whatever thread they change.
class Deck {
 public:
  struct Loaded {
    std::shared_ptr<const Recording> recording;
    juce::String name;     // Empty for the shiny thing.
    juce::String problem;  // Why what is attached can't be played, so that this is silence.
  };

  // `presets` must outlive it.
  explicit Deck(audio::Presets& presets);
  ~Deck();

  // Reads it, on the message thread. Returns what is wrong with it, and then nothing changes.
  juce::String Load(const juce::File& file);
  // Back to the shiny thing.
  void Eject();
  Loaded loaded() const;

  // What to play now, on the audio thread. Good until it next asks.
  const Recording& Take() { return *next_.Take(); }

  // Where the last note is in it, 0..1, or below 0 between notes. For the editor to draw.
  std::atomic<float> place{-1.0f};

 private:
  void Follow(const audio::Attachment& attachment);

  audio::Presets& presets_;
  juce::CriticalSection lock_;  // Of the next, and never on the audio thread.
  Loaded loaded_;
  Handoff<Recording> next_;
};

}  // namespace magpie

#endif
