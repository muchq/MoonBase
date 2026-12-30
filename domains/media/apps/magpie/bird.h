#ifndef DOMAINS_MEDIA_APPS_MAGPIE_BIRD_H
#define DOMAINS_MEDIA_APPS_MAGPIE_BIRD_H

#include <juce_graphics/juce_graphics.h>

#include "domains/media/libs/audio/ui/poster.h"

namespace magpie {

// A magpie looking to the right, in a square of 1 whose bottom middle is between its feet.
juce::Path BirdPath();
// The same in its colours, this high, standing on a point.
void DrawBird(juce::Graphics& g, juce::Point<float> feet, float height, juce::Colour dark);

// For its About: one on a wave, which hops when it is clicked. `wave` is the colour of that.
audio::Poster AboutPoster(juce::Colour wave, juce::Colour dark);

}  // namespace magpie

#endif
