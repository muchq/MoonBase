#ifndef DOMAINS_MEDIA_APPS_BELFRY_NIGHT_H
#define DOMAINS_MEDIA_APPS_BELFRY_NIGHT_H

#include <juce_graphics/juce_graphics.h>

namespace belfry {

inline const juce::Colour kParchment{0xfff6efe0};
inline const juce::Colour kGlowworm{0xffc3f26b};  // All that the player sets.
inline const juce::Colour kBronze{0xffd99a4e};
inline const juce::Colour kInk{0xff160d24};  // Bats, and what stands before the sky.

// The wall of the tower, upright, for a Backdrop.
juce::Image Masonry(int width, int height);

// The top of a knob, whose radius is 1, turned like a bell, and a dressed stone, in points: see
// texture.h.
juce::Colour Turned(juce::Colour colour, juce::Point<float> at);
juce::Colour Stone(juce::Colour colour, juce::Point<float> at);

// Dusk, from plum down to embers.
void DrawSky(juce::Graphics& g, juce::Rectangle<float> area);

// A bat on the wing, 1 across about its middle. `flap` goes from -1, wings down, to 1.
juce::Path BatPath(float flap);

// A bell this high, hung from the point and swung by an angle, with its clapper behind it.
void DrawBell(juce::Graphics& g, juce::Point<float> from, float height, float angle);
juce::Rectangle<float> BellArea(juce::Point<float> from, float height);

}  // namespace belfry

#endif
