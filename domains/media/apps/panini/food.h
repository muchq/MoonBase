#ifndef DOMAINS_MEDIA_APPS_GALAH_BIRD_H
#define DOMAINS_MEDIA_APPS_GALAH_BIRD_H

#include <juce_graphics/juce_graphics.h>

#include <array>

#include "domains/media/libs/audio/dsp/equalizer.h"

namespace galah {

// What a bird looks like, for a band each. All of them can be seen around Melbourne.
struct Plumage {
  const char* name;
  juce::Colour cap;  // Of its knobs too.
  juce::Colour face;
  juce::Colour body;
  juce::Colour belly;
  juce::Colour wing;
  juce::Colour beak;
  float beak_long;
  float beak_deep;
  float tail;    // How far up it is held: 0 hangs down, and 1 stands up.
  float tall;    // Beside the others.
  bool crested;  // As cockatoos are.
  bool masked;   // With a dark stripe through the eye.
};
inline const std::array<Plumage, audio::EqualizerSettings::kBands> kBirds{{
    {.name = "kookaburra",
     .cap = juce::Colour(0xff8a5f3c),
     .face = juce::Colour(0xfff7ead2),
     .body = juce::Colour(0xfff3e3c6),
     .belly = juce::Colour(0xfffff6e6),
     .wing = juce::Colour(0xff6b4a33),
     .beak = juce::Colour(0xff3a322e),
     .beak_long = 1.5f,
     .beak_deep = 1.2f,
     .tail = 0.15f,
     .tall = 1.12f,
     .crested = false,
     .masked = true},
    {.name = "galah",
     .cap = juce::Colour(0xffffd3dc),
     .face = juce::Colour(0xffef6f8f),
     .body = juce::Colour(0xffe8577d),
     .belly = juce::Colour(0xfff27d9b),
     .wing = juce::Colour(0xff9aa3b5),
     .beak = juce::Colour(0xfff2e6d0),
     .beak_long = 0.6f,
     .beak_deep = 1.25f,
     .tail = 0.0f,
     .tall = 1.0f,
     .crested = true,
     .masked = false},
    {.name = "rainbow lorikeet",
     .cap = juce::Colour(0xff2f58c9),
     .face = juce::Colour(0xff2f58c9),
     .body = juce::Colour(0xff2f9b45),
     .belly = juce::Colour(0xfff58a1f),
     .wing = juce::Colour(0xff1f7f3a),
     .beak = juce::Colour(0xffe5392b),
     .beak_long = 0.65f,
     .beak_deep = 1.1f,
     .tail = 0.05f,
     .tall = 0.92f,
     .crested = false,
     .masked = false},
    {.name = "fairy-wren",
     .cap = juce::Colour(0xff35a7f0),
     .face = juce::Colour(0xff6cc5fa),
     .body = juce::Colour(0xff17254d),
     .belly = juce::Colour(0xffeee9f0),
     .wing = juce::Colour(0xff6d5647),
     .beak = juce::Colour(0xff1a1a22),
     .beak_long = 0.8f,
     .beak_deep = 0.45f,
     .tail = 1.0f,
     .tall = 0.78f,
     .crested = false,
     .masked = true},
}};

struct Pose {
  float wide = 1.0f;    // 1 is as nature has it.
  float sing = 0.0f;    // How far open its beak is, up to 1.
  float flap = 0.0f;    // Its wings are folded at 0, and right up at 1.
  float turn = 0.0f;    // Radians.
  bool left = false;    // Which way it faces.
  bool asleep = false;  // Eyes shut and faded.
};

// `feet` is where it stands, and an ordinary bird is about `tall` from there up.
void DrawBird(juce::Graphics& g, const Plumage& plumage, juce::Point<float> feet, float tall,
              const Pose& pose);

}  // namespace galah

#endif
