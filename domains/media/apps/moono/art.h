#ifndef DOMAINS_MEDIA_APPS_MOONO_ART_H
#define DOMAINS_MEDIA_APPS_MOONO_ART_H

#include <juce_graphics/juce_graphics.h>

#include "domains/media/libs/audio/ui/backdrop.h"

// What Moono adds to the shared look.
namespace moono {

// White over the nebula: the curves in the window.
inline const juce::Colour kVeil{0x59ffffff};  // The envelope, further off.
inline const juce::Colour kMist{0xb8ffffff};

// Each source has a colour of its own.
inline const juce::Colour kLfoColour{0xff7434d8};
inline const juce::Colour kEnvelopeColour{0xffc2410c};
inline const juce::Colour kEnvelopeText{0xffa8370a};  // Darker, to read on a card.

// Deep Space's own pictures. Every open editor shares them.
struct Art {
  Art();
  juce::Image planet;
  audio::look::Backdrop nebula;
};

}  // namespace moono

#endif
