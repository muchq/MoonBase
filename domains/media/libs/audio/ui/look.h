#ifndef DOMAINS_MEDIA_LIBS_AUDIO_UI_LOOK_H
#define DOMAINS_MEDIA_LIBS_AUDIO_UI_LOOK_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <map>
#include <tuple>
#include <vector>

#include "domains/media/libs/audio/ui/AudioAssets.h"
#include "domains/media/libs/audio/ui/surface.h"
#include "domains/media/libs/audio/ui/texture.h"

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

  // What the knobs of each card in turn are, with draw_key for keys. With none, all
  // are plain.
  std::vector<juce::Colour> caps = {};
  // The light from under a key. If clear, nothing has any.
  juce::Colour glow = {};
  // How those two are drawn: see texture.h.
  juce::Colour (*draw_cap)(juce::Colour, juce::Point<float>) = Planet;
  juce::Colour (*draw_key)(juce::Colour, juce::Point<float>) = Cloud;
  // Made of nothing: plain areas of colour, without light or shadow.
  bool flat = false;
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
    .caps = {juce::Colour(0xffff4fa0), juce::Colour(0xff4b7bff), juce::Colour(0xffb0603c),
             juce::Colour(0xff9be84a), juce::Colour(0xffffc53a), juce::Colour(0xffc9d6ff)},
    .glow = juce::Colour(0xffff3fc8),
};
// A control panel left out in the rain.
inline const Theme kRust{
    .ink = juce::Colour(0xfff6ecd2),
    .muted = juce::Colour(0xffe2d8ba),
    .track = juce::Colour(0xff23261f),
    .blue = juce::Colour(0xffffb12e),
    .name = juce::Colour(0xff1a1208),
    .menu = juce::Colour(0xff2f342b),
    .edge = juce::Colour(0xff0c0a07),
    .panel = juce::Colours::transparentBlack,
    .card = juce::Colour(0xff3d463b),
    .well = juce::Colour(0xff1c1d18),
    .key = juce::Colour(0xff2b2a26),
    .key_down = juce::Colour(0xff1a1916),
    .knob = juce::Colour(0xff5a5a50),
    .caps = {juce::Colour(0xffd2402f), juce::Colour(0xffe0a62c), juce::Colour(0xff64964a),
             juce::Colour(0xff4478b0), juce::Colour(0xff96609a), juce::Colour(0xff2fb59a),
             juce::Colour(0xff805036), juce::Colour(0xffd8ccb0), juce::Colour(0xfff080a8),
             juce::Colour(0xff2f3c78)},
    .draw_cap = Bakelite,
    .draw_key = Steel,
};

// For an app that is open all day, and where the work is what should stand out.
inline const Theme kSlate{
    .ink = juce::Colour(0xffececee),
    .muted = juce::Colour(0xffabadb3),
    .track = juce::Colour(0xff18191b),
    .blue = juce::Colour(0xfff2a63b),
    .name = juce::Colour(0xff17130c),
    .menu = juce::Colour(0xff2c2d31),
    .edge = juce::Colour(0xff121314),
    .panel = juce::Colour(0xff2a2b2e),
    .card = juce::Colour(0xff3c3e43),
    .well = juce::Colour(0xff1d1e20),
    .key = juce::Colour(0xff38393e),
    .key_down = juce::Colour(0xff242528),
    .knob = juce::Colour(0xff4a4c52),
    .caps = {juce::Colour(0xffd9584c), juce::Colour(0xffd9a441), juce::Colour(0xff6fb564),
             juce::Colour(0xff4f93d2), juce::Colour(0xff9a70c8), juce::Colour(0xff3fb3a4),
             juce::Colour(0xff8f6a4a), juce::Colour(0xffc9c2b2), juce::Colour(0xffe67fb0),
             juce::Colour(0xff6c63e0)},
    .flat = true,
};

// The same in daylight.
inline const Theme kChalk{
    .ink = juce::Colour(0xff1d1e21),
    .muted = juce::Colour(0xff55585f),
    .track = juce::Colour(0xffc0c2c9),
    .blue = juce::Colour(0xffa85000),
    .name = juce::Colour(0xffffffff),
    .menu = juce::Colour(0xfffafafb),
    .edge = juce::Colour(0xffc4c6cc),
    .panel = juce::Colour(0xffe6e7ea),
    .card = juce::Colour(0xffd9dbe0),
    .well = juce::Colour(0xfff2f2f4),
    .key = juce::Colour(0xfffafafb),
    .key_down = juce::Colour(0xffe2e3e7),
    .knob = juce::Colour(0xffbcbfc6),
    .caps = {juce::Colour(0xffc23b30), juce::Colour(0xff946200), juce::Colour(0xff3a7d33),
             juce::Colour(0xff2a6dad), juce::Colour(0xff8048b5), juce::Colour(0xff0f7a6e),
             juce::Colour(0xff7a5230), juce::Colour(0xff646a6e), juce::Colour(0xffb03a8c),
             juce::Colour(0xff3a2fa0)},
    .flat = true,
};

inline constexpr int kGrid = 8;    // Every edge lands on a multiple of this.
inline constexpr int kSpill = 12;  // How far the light from under things reaches.
inline constexpr float kStroke = 3.0f;
inline constexpr float kTextSize = 13.0f;
inline constexpr float kSmall = 11.5f;  // Where there is a lot to show.

// The bundled typeface, in its one weight.
juce::Font Type(float height = kTextSize);

struct Inter {
  juce::Typeface::Ptr typeface = juce::Typeface::createSystemTypefaceFor(
      AudioAssets::data_Inter_Medium_ttf, AudioAssets::data_Inter_Medium_ttfSize);
};

// The raised and sunken parts, at the sizes they are drawn. Every open editor
// shares them.
class Parts {
 public:
  // A knob in its well, without its pointer. It is plain if `cap` is clear.
  const juce::Image& Dial(const Theme& theme, int size, juce::Colour cap);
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

// The arc of a dial, `inset` from its edge, between two positions on its travel.
void DrawArc(juce::Graphics& g, juce::Rectangle<float> dial, float inset,
             juce::Slider::RotaryParameters travel, float from, float to, juce::Colour colour,
             bool lit = true, float width = kStroke);

class LookAndFeel final : public juce::LookAndFeel_V4 {
 public:
  explicit LookAndFeel(const Theme& theme);

  void TakeColours();  // Again, after a change in the theme.

  const Theme& theme() const { return theme_; }

  juce::Font getPopupMenuFont() override { return Type(); }
  void drawPopupMenuSectionHeader(juce::Graphics& g, const juce::Rectangle<int>& area,
                                  const juce::String& name) override;
  void drawMenuBarBackground(juce::Graphics& g, int, int, bool, juce::MenuBarComponent&) override;
  void drawMenuBarItem(juce::Graphics& g, int width, int height, int, const juce::String& name,
                       bool over, bool open, bool, juce::MenuBarComponent& bar) override;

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

  bool in_use = true;  // Or its ring is gray.
  juce::Colour cap;    // What it is, or clear for a plain one.

 private:
  const juce::SharedResourcePointer<Parts> parts_;
};

}  // namespace audio::look

#endif
