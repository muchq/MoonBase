#ifndef DOMAINS_MEDIA_LIBS_AUDIO_UI_LOOK_H
#define DOMAINS_MEDIA_LIBS_AUDIO_UI_LOOK_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <map>
#include <tuple>
#include <vector>

#include "domains/media/libs/audio/ui/AudioAssets.h"
#include "domains/media/libs/audio/ui/surface.h"

// The visual language, shared with TippyCasts' Deep Space in Light. Moono's
// README.md has the rules. Every edge lands on the grid. A plug-in adds colours
// for its sources and whatever is in its window.
namespace audio::look {

// The colours of an editor, and of what it is made of.
struct Theme {
  // Text and marks on a card.
  juce::Colour ink;    // Names.
  juce::Colour muted;  // Readings and anything unselected.
  juce::Colour track;  // Empty tracks.
  juce::Colour blue;   // What the player has set.
  juce::Colour name;   // Of a source, on its handle.
  juce::Colour menu;
  juce::Colour edge;  // Beside whatever is cut into the surface.

  // Glass, and how much of it.
  juce::Colour panel;
  juce::Colour card;
  juce::Colour well;
  juce::Colour key;
  juce::Colour key_down;
  juce::Colour knob;

  // What the knobs of each card in turn are, with cloud for keys. With none, all
  // are plain.
  std::vector<juce::Colour> planets = {};
  // The light from under a key. If clear, nothing has any.
  juce::Colour glow = {};
};

inline const Theme kDay{
    .ink = juce::Colour(0xff1b1433),
    .muted = juce::Colour(0xff5a5478),
    .track = juce::Colour(0xffcdc8e2),
    .blue = juce::Colour(0xff0a63e8),
    .name = juce::Colour(0xffffffff),
    .menu = juce::Colour(0xfff4f2fb),
    .edge = juce::Colour(0xffffffff),
    .panel = juce::Colour(0x8cffffff),
    .card = juce::Colour(0xb8ffffff),
    .well = juce::Colour(0x4dd8d2ee),
    .key = juce::Colour(0xa6ffffff),
    .key_down = juce::Colour(0xb3dfeaff),
    .knob = juce::Colour(0xe6f7f5ff),
};
inline const Theme kNight{
    .ink = juce::Colour(0xfff1eeff),
    .muted = juce::Colour(0xffb9b2dc),
    .track = juce::Colour(0xff3b3466),
    .blue = juce::Colour(0xff35c3ff),
    .name = juce::Colour(0xff120b2c),
    .menu = juce::Colour(0xff1d1740),
    .edge = juce::Colour(0xff000000),
    .panel = juce::Colour(0x99100a2c),
    .card = juce::Colour(0xa8181038),
    .well = juce::Colour(0x66060318),
    .key = juce::Colour(0xff24105c),
    .key_down = juce::Colour(0xff160a3a),
    .knob = juce::Colour(0xff3d3570),
    .planets = {juce::Colour(0xffff4fa0), juce::Colour(0xff4b7bff), juce::Colour(0xff9be84a),
                juce::Colour(0xffffc53a), juce::Colour(0xffc9d6ff)},
    .glow = juce::Colour(0xffff3fc8),
};
// Night by a full moon.
inline const Theme kMoonlight{
    .ink = juce::Colour(0xfff2fbf7),
    .muted = juce::Colour(0xffa9cbc6),
    .track = juce::Colour(0xff24504f),
    .blue = juce::Colour(0xffffe6a3),
    .name = juce::Colour(0xff04181c),
    .menu = juce::Colour(0xff0a2a2f),
    .edge = juce::Colour(0xff000000),
    .panel = juce::Colour(0x99041a20),
    .card = juce::Colour(0xd4062329),
    .well = juce::Colour(0x66020f12),
    .key = juce::Colour(0xff0b3a44),
    .key_down = juce::Colour(0xff06262d),
    .knob = juce::Colour(0xff2b5f63),
    .planets = {juce::Colour(0xffff4a5c), juce::Colour(0xffffc020), juce::Colour(0xff58d66a),
                juce::Colour(0xff3388ff), juce::Colour(0xffc070ff), juce::Colour(0xffa87c48),
                juce::Colour(0xff10e0e0), juce::Colour(0xffdfe8ea)},
    .glow = juce::Colour(0xff2fd6c8),
};

inline constexpr int kGrid = 8;    // Every edge lands on a multiple of this.
inline constexpr int kSpill = 12;  // How far the light from under things reaches.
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
  // A knob in its well, without its pointer. It is plain if `planet` is clear.
  const juce::Image& Dial(const Theme& theme, int size, juce::Colour planet);
  const juce::Image& Key(const Theme& theme, int width, int height, bool down);
  // The light round something this size, for kSpill beyond it on every side.
  const juce::Image& Glow(int width, int height, float corner, juce::Colour colour);
  const juce::Image& Handle(int width, int height, juce::Colour colour);

 private:
  using Part = std::tuple<const void*, int, int, juce::uint32>;
  template <typename Make>
  const juce::Image& Once(Part part, Make make);

  std::map<Part, juce::Image> parts_;
};

// The part of a key that stands up.
juce::Rectangle<int> KeyTop(juce::Rectangle<int> key);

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
  explicit LookAndFeel(const Theme& theme);

  const Theme& theme() const { return theme_; }

  juce::Font getPopupMenuFont() override { return Type(); }
  void drawPopupMenuSectionHeader(juce::Graphics& g, const juce::Rectangle<int>& area,
                                  const juce::String& name) override;

 private:
  const Theme& theme_;
  juce::SharedResourcePointer<Inter> inter_;  // Loaded once, while any editor is open.
};

// The theme of the editor it is in.
const Theme& ThemeOf(const juce::Component& component);

// A knob in its well, inside its ring.
class Dial final : public juce::Slider {
 public:
  Dial() : Slider(RotaryHorizontalVerticalDrag, NoTextBox) {}

  void paint(juce::Graphics& g) override;

  bool in_use = true;   // Or its ring is gray.
  juce::Colour planet;  // What it is, or clear for a plain one.

 private:
  const juce::SharedResourcePointer<Parts> parts_;
};

}  // namespace audio::look

#endif
