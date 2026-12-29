#ifndef DOMAINS_MEDIA_LIBS_AUDIO_UI_REDUCTION_TAG_H
#define DOMAINS_MEDIA_LIBS_AUDIO_UI_REDUCTION_TAG_H

#include <juce_gui_basics/juce_gui_basics.h>

#include "domains/media/libs/audio/ui/look.h"

namespace audio {

// Says the most the sound was turned down lately, for long enough to read.
class ReductionTag {
 public:
  static constexpr float kHeight = 5.0f * look::kGrid;

  // Once a frame, at 30 a second.
  void Add(float db);

  juce::String Text() const;
  void Draw(juce::Graphics& g, juce::Rectangle<float> area, juce::Colour ink,
            juce::Colour paper) const;

 private:
  float worst_db_ = 0.0f;
  int frames_left_ = 0;
};

}  // namespace audio

#endif
