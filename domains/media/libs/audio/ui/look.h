#ifndef DOMAINS_MEDIA_LIBS_AUDIO_UI_LOOK_H
#define DOMAINS_MEDIA_LIBS_AUDIO_UI_LOOK_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <map>
#include <tuple>

#include "domains/media/libs/audio/ui/AudioAssets.h"
#include "domains/media/libs/audio/ui/surface.h"

// The visual language, shared with TippyCasts' Deep Space in Light. Moono's
// README.md has the rules. Every edge lands on the grid. A plug-in adds colours
// for its sources and whatever is in its window.
namespace audio::look {

// Text and marks on a card.
inline const juce::Colour kInk{0xff1b1433};    // Names.
inline const juce::Colour kMuted{0xff5a5478};  // Readings and anything unselected.
inline const juce::Colour kTrack{0xffcdc8e2};  // Empty tracks.
inline const juce::Colour kCap{0xffffffff};
inline const juce::Colour kMenu{0xfff4f2fb};

// What the player has set.
inline const juce::Colour kBlue{0xff0a63e8};

inline constexpr int kGrid = 8;  // Every edge lands on a multiple of this.
inline constexpr float kStroke = 3.0f;
inline constexpr float kTextSize = 13.0f;

// The bundled typeface, in its one weight and size.
juce::Font Type();

struct Inter {
  juce::Typeface::Ptr typeface = juce::Typeface::createSystemTypefaceFor(
      AudioAssets::data_Inter_Medium_ttf, AudioAssets::data_Inter_Medium_ttfSize);
};

// The raised and sunken parts, at the sizes they are drawn. Every open editor
// shares them.
class Parts {
 public:
  // A knob in its well, without its pointer.
  const juce::Image& Dial(int size);
  const juce::Image& Key(int width, int height, bool down);
  const juce::Image& Handle(int width, int height, juce::Colour colour);

 private:
  using Part = std::tuple<int, int, juce::uint32>;
  template <typename Make>
  const juce::Image& Once(Part part, Make make);

  std::map<Part, juce::Image> parts_;
};

// Draws one of the pictures above where it belongs.
void Place(juce::Graphics& g, const juce::Image& picture, juce::Rectangle<int> area);

// Points down, or turned clockwise from there.
void DrawChevron(juce::Graphics& g, juce::Point<float> centre, float turns);

// The arc of a dial, `ring` steps in from the edge, between two positions on
// its travel.
void DrawArc(juce::Graphics& g, juce::Rectangle<float> dial, int ring,
             juce::Slider::RotaryParameters travel, float from, float to, juce::Colour colour,
             bool lit = true);

class LookAndFeel final : public juce::LookAndFeel_V4 {
 public:
  LookAndFeel();

  juce::Font getPopupMenuFont() override { return Type(); }
  void drawPopupMenuSectionHeader(juce::Graphics& g, const juce::Rectangle<int>& area,
                                  const juce::String& name) override;

  void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height, float position,
                        float start_angle, float end_angle, juce::Slider& slider) override;

 private:
  juce::SharedResourcePointer<Parts> parts_;
  juce::SharedResourcePointer<Inter> inter_;  // Loaded once, while any editor is open.
};

}  // namespace audio::look

#endif
