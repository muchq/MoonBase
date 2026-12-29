#ifndef DOMAINS_MEDIA_APPS_HOPSCOTCH_CHALK_H
#define DOMAINS_MEDIA_APPS_HOPSCOTCH_CHALK_H

#include <juce_graphics/juce_graphics.h>

#include <array>
#include <cstddef>

namespace hopscotch {

inline const juce::Colour kWhite{0xfff7f3e6};
// The rest of the box, in the order that the squares and the cards take them.
inline const std::array<juce::Colour, 5> kSticks{juce::Colour(0xffff9ec6), juce::Colour(0xffffe27a),
                                                 juce::Colour(0xff8fd6ff), juce::Colour(0xffa5ecb4),
                                                 juce::Colour(0xffcdb8ff)};

// A box of chalk to draw with. It skips over the grain of the ground.
class Box {
 public:
  Box();
  juce::FillType White(float opacity = 1.0f) const { return Lightly(white_, opacity); }
  juce::FillType Stick(size_t i, float opacity = 1.0f) const {
    return Lightly(sticks_[i % sticks_.size()], opacity);
  }

 private:
  static juce::FillType Lightly(juce::FillType chalk, float opacity) {
    chalk.setOpacity(opacity);
    return chalk;
  }

  juce::FillType white_;
  std::array<juce::FillType, 5> sticks_;
};

// The top of a stick, whose radius is 1, and dusty slate, in points: see texture.h.
juce::Colour Cap(juce::Colour colour, juce::Point<float> at);
juce::Colour Slate(juce::Colour colour, juce::Point<float> at);

// Playground tarmac.
juce::Image Tarmac(int width, int height);

// A small smooth stone, to throw.
void DrawStone(juce::Graphics& g, juce::Point<float> middle, float size, juce::Colour colour);

}  // namespace hopscotch

#endif
