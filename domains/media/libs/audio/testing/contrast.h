#ifndef DOMAINS_MEDIA_LIBS_AUDIO_TESTING_CONTRAST_H
#define DOMAINS_MEDIA_LIBS_AUDIO_TESTING_CONTRAST_H

#include <juce_graphics/juce_graphics.h>

#include <algorithm>
#include <cmath>

// How well text shows, as WCAG measures it.
namespace audio::testing {

inline float Luminance(juce::Colour colour) {
  const auto linear = [](float c) {
    return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
  };
  return 0.2126f * linear(colour.getFloatRed()) + 0.7152f * linear(colour.getFloatGreen()) +
         0.0722f * linear(colour.getFloatBlue());
}

// WCAG contrast ratio.
inline float Contrast(juce::Colour a, juce::Colour b) {
  const float la = Luminance(a), lb = Luminance(b);
  return (std::max(la, lb) + 0.05f) / (std::min(la, lb) + 0.05f);
}

// The least contrast a colour has with anywhere in an area of a picture.
inline float LeastContrast(const juce::Image& image, juce::Rectangle<int> area, juce::Colour text) {
  float least = 21.0f;
  for (int y = area.getY(); y < area.getBottom(); ++y)
    for (int x = area.getX(); x < area.getRight(); ++x)
      least = std::min(least, Contrast(text, image.getPixelAt(x, y)));
  return least;
}

}  // namespace audio::testing

#endif
