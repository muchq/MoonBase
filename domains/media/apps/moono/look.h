#ifndef DOMAINS_MEDIA_APPS_MOONO_LOOK_H
#define DOMAINS_MEDIA_APPS_MOONO_LOOK_H

#include <juce_gui_basics/juce_gui_basics.h>

#include "domains/media/apps/moono/MoonoAssets.h"

// The visual language, shared with TippyCasts' Deep Space in Light. README.md
// has the rules. Every colour comes from here, and every edge lands on the
// grid.
namespace moono::look {

// White over the nebula: the curves and the ground, then the cards on it.
inline const juce::Colour kVeil{0x59ffffff};  // The envelope, further off.
inline const juce::Colour kMist{0xb8ffffff};
inline const juce::Colour kCard{0xccffffff};

// Text and marks on a card.
inline const juce::Colour kInk{0xff1b1433};    // Names.
inline const juce::Colour kMuted{0xff5a5478};  // Readings and anything unselected.
inline const juce::Colour kTrack{0xffcdc8e2};  // Empty tracks.
inline const juce::Colour kCap{0xffffffff};

// What the player has set.
inline const juce::Colour kBlue{0xff0a63e8};

// What moves it: each source has a colour of its own.
inline const juce::Colour kLfoColour{0xff7434d8};
inline const juce::Colour kEnvelopeColour{0xffc2410c};

inline constexpr int kGrid = 8;  // Every edge lands on a multiple of this.
inline constexpr float kStroke = 3.0f;
inline constexpr float kTextSize = 13.0f;

// The bundled typeface, in its one weight and size.
juce::Font Type();

struct Inter {
  juce::Typeface::Ptr typeface = juce::Typeface::createSystemTypefaceFor(
      MoonoAssets::data_Inter_Medium_ttf, MoonoAssets::data_Inter_Medium_ttfSize);
};

// Deep Space's own pictures.
struct Art {
  juce::Image nebula = juce::ImageFileFormat::loadFrom(
      MoonoAssets::data_SpaceDay_jpg, static_cast<size_t>(MoonoAssets::data_SpaceDay_jpgSize));
  juce::Image planet =
      juce::ImageFileFormat::loadFrom(MoonoAssets::data_SpacePlanet_png,
                                      static_cast<size_t>(MoonoAssets::data_SpacePlanet_pngSize));
};

// The arc of a dial, `ring` steps in from the edge, between two positions on
// its travel.
void DrawArc(juce::Graphics& g, juce::Rectangle<float> dial, int ring,
             juce::Slider::RotaryParameters travel, float from, float to, juce::Colour colour);

class LookAndFeel final : public juce::LookAndFeel_V4 {
 public:
  LookAndFeel() { setColour(juce::Slider::rotarySliderFillColourId, kBlue); }

  void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height, float position,
                        float start_angle, float end_angle, juce::Slider& slider) override;

 private:
  juce::SharedResourcePointer<Art> art_;
  juce::SharedResourcePointer<Inter> inter_;  // Loaded once, while any editor is open.
};

}  // namespace moono::look

#endif
