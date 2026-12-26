#ifndef DOMAINS_MEDIA_APPS_MONOSYNTH_LOOK_H
#define DOMAINS_MEDIA_APPS_MONOSYNTH_LOOK_H

#include <juce_gui_basics/juce_gui_basics.h>

#include "domains/media/apps/monosynth/typeface.h"

// The visual language, shared with TippyCasts: dusk over hills. README.md has
// the rules; editor_test.cc enforces them. Editor code takes every colour,
// size and distance from here.
namespace monosynth::look {

// Backgrounds, from the ground up to the horizon.
inline const juce::Colour kNight{0xff0d1632};
inline const juce::Colour kDusk{0xff232f64};
inline const juce::Colour kPlum{0xff77588c};

// Text and marks on them.
inline const juce::Colour kPaper{0xffedeefe};  // Names.
inline const juce::Colour kHaze{0xffa9afd6};   // Readings and anything unselected.
inline const juce::Colour kLine{0xff323b5e};   // Hairlines and empty tracks.

// What the player has set. Nothing else is warm.
inline const juce::Colour kPeach{0xffffce97};

inline constexpr int kGrid = 8;  // Every edge lands on a multiple of this.
inline constexpr float kStroke = 3.0f;
inline constexpr float kTitleSize = 24.0f;
inline constexpr float kTextSize = 13.0f;

// The bundled typeface: one weight, two sizes.
juce::Font Type(float size);

struct Inter {
  juce::Typeface::Ptr typeface =
      juce::Typeface::createSystemTypefaceFor(kInterMedium, kInterMediumSize);
};

class LookAndFeel final : public juce::LookAndFeel_V4 {
 public:
  juce::Typeface::Ptr getTypefaceForFont(const juce::Font&) override;
  void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height, float position,
                        float start_angle, float end_angle, juce::Slider& slider) override;

 private:
  juce::SharedResourcePointer<Inter> inter_;  // Loaded once, while any editor is open.
};

}  // namespace monosynth::look

#endif
