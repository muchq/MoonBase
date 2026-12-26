#include "domains/media/apps/monosynth/look.h"

namespace monosynth::look {
juce::Font Type(float size) {
  const juce::SharedResourcePointer<Inter> inter;
  return juce::Font(juce::FontOptions(inter->typeface).withPointHeight(size));
}

juce::Typeface::Ptr LookAndFeel::getTypefaceForFont(const juce::Font&) { return inter_->typeface; }

void LookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                                   float position, float start_angle, float end_angle,
                                   juce::Slider& slider) {
  const auto bounds = juce::Rectangle<int>(x, y, width, height).toFloat().reduced(kStroke);
  const auto centre = bounds.getCentre();
  const float radius = bounds.getWidth() / 2.0f;
  const float angle = start_angle + position * (end_angle - start_angle);
  const juce::PathStrokeType stroke(kStroke, juce::PathStrokeType::curved,
                                    juce::PathStrokeType::rounded);
  const auto arc = [&](float to) {
    juce::Path path;
    path.addCentredArc(centre.x, centre.y, radius, radius, 0.0f, start_angle, to, true);
    return path;
  };

  g.setColour(kLine);
  g.strokePath(arc(end_angle), stroke);
  if (position > 0.0f) {
    g.setColour(kPeach);
    g.strokePath(arc(angle), stroke);
  }

  const float cap = radius - 2.0f * kStroke;
  g.setColour(slider.isMouseOverOrDragging() ? kDusk.brighter(0.15f) : kDusk);
  g.fillEllipse(juce::Rectangle<float>(2.0f * cap, 2.0f * cap).withCentre(centre));
  g.setColour(kPaper);
  g.drawLine({centre.getPointOnCircumference(cap * 0.4f, angle),
              centre.getPointOnCircumference(cap * 0.8f, angle)},
             kStroke);
}

}  // namespace monosynth::look
