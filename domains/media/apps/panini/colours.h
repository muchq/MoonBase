#ifndef DOMAINS_MEDIA_APPS_PANINI_COLOURS_H
#define DOMAINS_MEDIA_APPS_PANINI_COLOURS_H

#include <juce_graphics/juce_graphics.h>

#include <array>

#include "domains/media/libs/audio/dsp/equalizer.h"

namespace panini {

inline const juce::Colour kInk{0xff2b2622};
inline const juce::Colour kPaper{0xfffbf9f4};

// Of each band, wherever it is: mustard, tomato, basil and red onion.
inline const std::array<juce::Colour, audio::EqualizerSettings::kBands> kBandColours{
    juce::Colour(0xffc4902f), juce::Colour(0xffb84a35), juce::Colour(0xff58783f),
    juce::Colour(0xff7a5478)};

}  // namespace panini

#endif
