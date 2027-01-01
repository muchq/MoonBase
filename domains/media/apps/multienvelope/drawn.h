#ifndef DOMAINS_MEDIA_APPS_MULTIENVELOPE_DRAWN_H
#define DOMAINS_MEDIA_APPS_MULTIENVELOPE_DRAWN_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <cstddef>

#include "domains/media/apps/multienvelope/bank.h"
#include "domains/media/apps/multienvelope/shape.h"
#include "domains/media/libs/audio/presets/presets.h"

namespace multienvelope {

// What each output's custom shape is until it is drawn on: an envelope that falls away
// through a point it holds at, and an LFO that goes up and comes back.
Shapes FreshShapes();

// The shapes as text, for a project or a preset to keep. Whatever text comes back is shapes:
// what is missing is fresh, and what is out of range is moved in.
juce::String Written(const Shapes& shapes);
Shapes Read(const juce::String& text);

// The shapes drawn by hand. They are no parameters, so they are attached to the sound, and
// go wherever that does: see Presets::Attach. A built-in sound leaves them as they are.
class Drawn {
 public:
  // `presets` must outlive it, and attaches nothing else.
  explicit Drawn(audio::Presets& presets);
  ~Drawn();

  // Not for the audio thread.
  Shapes All() const;
  // From the message thread. The project has something new to save.
  void Set(size_t output, const Shape& shape);

  // For the audio thread, which never waits: copies them over `shapes` if they have changed
  // since `seen`, which starts at 0 and is its to keep.
  void Take(Shapes& shapes, int& seen) const;

 private:
  audio::Presets& presets_;
  mutable juce::SpinLock lock_;
  Shapes shapes_ = FreshShapes();
  std::atomic<int> version_{1};
};

}  // namespace multienvelope

#endif
