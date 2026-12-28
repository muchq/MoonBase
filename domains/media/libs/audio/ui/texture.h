#ifndef DOMAINS_MEDIA_LIBS_AUDIO_UI_TEXTURE_H
#define DOMAINS_MEDIA_LIBS_AUDIO_UI_TEXTURE_H

#include <juce_graphics/juce_graphics.h>

// What things in Deep Space are made of, to draw a Block with.
namespace audio::look {

// A banded gas giant, mostly of one colour, whose radius is 1.
juce::Colour Planet(juce::Colour colour, juce::Point<float> at);

// Nebula, in points, dark enough to write on.
juce::Colour Cloud(juce::Colour colour, juce::Point<float> at);

}  // namespace audio::look

#endif
