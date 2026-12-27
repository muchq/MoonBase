#ifndef DOMAINS_MEDIA_APPS_MOONO_LOOK_H
#define DOMAINS_MEDIA_APPS_MOONO_LOOK_H

#include <juce_gui_basics/juce_gui_basics.h>

#include "domains/media/apps/moono/MoonoAssets.h"

// The visual language, shared with TippyCasts: dusk over hills. README.md has
// the rules. Every colour comes from here, and every edge lands on the grid.
namespace moono::look {

// Backgrounds, from the ground up to the horizon.
inline const juce::Colour kNight{0xff0d1632};
inline const juce::Colour kDusk{0xff232f64};
inline const juce::Colour kPlum{0xff77588c};
inline const juce::Colour kHill{0xff453f74};  // Between the two, for distance.

// Text and marks on them.
inline const juce::Colour kPaper{0xffedeefe};  // Names.
inline const juce::Colour kHaze{0xffa9afd6};   // Readings and anything unselected.
inline const juce::Colour kLine{0xff323b5e};   // Hairlines and empty tracks.

// What the player has set. Nothing else is warm.
inline const juce::Colour kPeach{0xffffce97};

inline constexpr int kGrid = 8;  // Every edge lands on a multiple of this.
inline constexpr float kStroke = 3.0f;
inline constexpr float kTextSize = 13.0f;

// The bundled typeface, in its one weight and size.
juce::Font Type();

struct Inter {
  juce::Typeface::Ptr typeface = juce::Typeface::createSystemTypefaceFor(
      MoonoAssets::data_Inter_Medium_ttf, MoonoAssets::data_Inter_Medium_ttfSize);
};

class LookAndFeel final : public juce::LookAndFeel_V4 {
 public:
  void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height, float position,
                        float start_angle, float end_angle, juce::Slider& slider) override;

 private:
  juce::SharedResourcePointer<Inter> inter_;  // Loaded once, while any editor is open.
};

}  // namespace moono::look

#endif
