#include "domains/media/apps/panini/fillings.h"

namespace panini {

void DrawSlice(juce::Graphics& g, size_t filling, juce::Point<float> centre, float size, bool on) {
  const auto colour = kFillings[filling].colour;
  const auto round = [&](float share) {
    juce::Path path;
    path.addEllipse(juce::Rectangle<float>(share * size, share * size).withCentre(centre));
    return path;
  };
  // Drawn 1 wide, about the middle.
  const auto place = juce::AffineTransform::scale(size).translated(centre);

  juce::Path edge = round(1.0f);
  if (filling == 2) {
    edge.clear();
    edge.startNewSubPath(-0.52f, 0.52f);
    edge.cubicTo(-0.72f, -0.1f, -0.2f, -0.62f, 0.52f, -0.52f);
    edge.cubicTo(0.62f, 0.2f, 0.1f, 0.72f, -0.52f, 0.52f);
    edge.closeSubPath();
    edge.applyTransform(place);
  }
  if (!on) {
    g.setColour(juce::Colour(0xffd9d2c5));
    g.fillPath(edge);
    g.setColour(juce::Colour(0xff8a8072));
    g.strokePath(edge, juce::PathStrokeType(1.5f));
    return;
  }

  g.setColour(colour);
  g.fillPath(edge);
  switch (filling) {
    case 0:
      g.setColour(juce::Colour(0xfffaf5e8));
      g.fillPath(round(0.7f));
      break;
    case 1: {
      juce::Path seeds;
      for (int i = 0; i < 5; ++i) {
        juce::Path one;
        one.addEllipse(-0.1f, -0.38f, 0.2f, 0.24f);
        one.applyTransform(juce::AffineTransform::rotation(juce::MathConstants<float>::twoPi *
                                                           static_cast<float>(i) / 5.0f));
        seeds.addPath(one);
      }
      g.setColour(juce::Colour(0xffe0a183));
      g.fillPath(seeds, place);
      break;
    }
    case 2: {
      juce::Path vein;
      vein.startNewSubPath(-0.44f, 0.44f);
      vein.lineTo(0.32f, -0.32f);
      g.setColour(juce::Colour(0xffb5c79a));
      g.strokePath(vein, juce::PathStrokeType(0.07f * size), place);
      break;
    }
    default:
      g.setColour(juce::Colour(0xff8a8a4a));
      g.fillPath(round(0.76f));
      g.setColour(juce::Colour(0xff332c25));
      g.fillPath(round(0.34f));
  }
  g.setColour(juce::Colour(0xff332c25));
  g.strokePath(edge, juce::PathStrokeType(1.5f));
}

}  // namespace panini
