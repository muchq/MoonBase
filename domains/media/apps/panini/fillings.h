#ifndef DOMAINS_MEDIA_APPS_PANINI_FILLINGS_H
#define DOMAINS_MEDIA_APPS_PANINI_FILLINGS_H

#include <juce_graphics/juce_graphics.h>

#include <array>
#include <cstddef>

#include "domains/media/libs/audio/dsp/equalizer.h"

namespace panini {

// What goes in, for a band each.
struct Filling {
  const char* name;
  juce::Colour colour;
};
inline const std::array<Filling, audio::EqualizerSettings::kBands> kFillings{{
    {"mozzarella", juce::Colour(0xffeee4cc)},
    {"tomato", juce::Colour(0xffb84a35)},
    {"basil", juce::Colour(0xff58783f)},
    {"olive", juce::Colour(0xff4d4438)},
}};

// A slice of it from above. One that is off is only an outline.
void DrawSlice(juce::Graphics& g, size_t filling, juce::Point<float> centre, float size, bool on);

}  // namespace panini

#endif
