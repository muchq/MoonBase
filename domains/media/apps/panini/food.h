#ifndef DOMAINS_MEDIA_APPS_PANINI_FOOD_H
#define DOMAINS_MEDIA_APPS_PANINI_FOOD_H

#include <juce_graphics/juce_graphics.h>

#include <array>
#include <cstddef>

#include "domains/media/libs/audio/dsp/equalizer.h"

namespace panini {

// What goes in, for a band each.
struct Food {
  const char* name;
  juce::Colour colour;
};
inline const std::array<Food, audio::EqualizerSettings::kBands> kFoods{{
    {"mozzarella", juce::Colour(0xfff6eedc)},
    {"tomato", juce::Colour(0xffd8402c)},
    {"basil", juce::Colour(0xff4a9a3c)},
    {"olive", juce::Colour(0xff7f8a35)},
}};

struct Pose {
  float wide = 1.0f;  // 1 is as it grew.
  float sing = 0.0f;  // How far open its mouth is, up to 1.
  float turn = 0.0f;  // Radians.
  float look = 0.0f;  // To the left at -1, and to the right at 1.
  bool blink = false;
  bool asleep = false;  // Eyes shut and faded.
};

// `foot` is what it sits on, and the tallest is about `tall` from there up.
void DrawFood(juce::Graphics& g, size_t food, juce::Point<float> foot, float tall,
              const Pose& pose);

// Half of it, on end, with the inside of the bread towards the other half.
void DrawBread(juce::Graphics& g, juce::Rectangle<float> area, bool on_left);

// Melted, along `path`, which is its middle.
void DrawCheese(juce::Graphics& g, const juce::Path& path, float thick);

}  // namespace panini

#endif
