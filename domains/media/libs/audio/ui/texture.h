#ifndef DOMAINS_MEDIA_LIBS_AUDIO_UI_TEXTURE_H
#define DOMAINS_MEDIA_LIBS_AUDIO_UI_TEXTURE_H

#include <juce_graphics/juce_graphics.h>

// What things are made of, to draw a Block with.
namespace audio::look {

// The same for the same whole numbers, 0..1.
float Hash(int x, int y);

// A banded gas giant, mostly of one colour, whose radius is 1.
juce::Colour Planet(juce::Colour colour, juce::Point<float> at);

// A cratered moon, whose radius is 1, lit from the upper left. `lit` is as much of it as a Moon
// has: see brand.h. The rest is `dark`.
juce::Colour Lunar(juce::Colour pale, juce::Colour dark, float lit, juce::Point<float> at);

// Nebula, in points, dark enough to write on.
juce::Colour Cloud(juce::Colour colour, juce::Point<float> at);

// A worn knob with a knurled edge, whose radius is 1.
juce::Colour Bakelite(juce::Colour colour, juce::Point<float> at);

// Brushed, in points.
juce::Colour Steel(juce::Colour colour, juce::Point<float> at);

// Bare metal long out in the rain, in points.
juce::Colour Rust(juce::Point<float> at);

// What is left of black and yellow stripes on it.
juce::Colour Warning(juce::Point<float> at);

// A plate of painted metal `size` across, in points from its middle. It rusts from
// the edges in, and stays whole where there is something to read.
juce::Colour Chipped(juce::Colour paint, juce::Point<float> at, juce::Point<float> size);

// The amber screen of a scope this size, in points from its middle.
juce::Colour Phosphor(juce::Point<float> at, juce::Point<float> size);

}  // namespace audio::look

#endif
