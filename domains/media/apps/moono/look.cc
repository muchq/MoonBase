#include "domains/media/apps/moono/look.h"

namespace moono::look {
juce::Font Type() {
  const juce::SharedResourcePointer<Inter> inter;
  return juce::Font(juce::FontOptions(inter->typeface).withPointHeight(kTextSize));
}

void DrawArc(juce::Graphics& g, juce::Rectangle<float> dial, int ring,
             juce::Slider::RotaryParameters travel, float from, float to, juce::Colour colour) {
  const float radius =
      dial.getWidth() / 2.0f - kStroke - static_cast<float>(ring) * (kStroke + 1.0f);
  const auto angle = [&](float position) {
    return juce::jmap(position, travel.startAngleRadians, travel.endAngleRadians);
  };
  juce::Path path;
  path.addCentredArc(dial.getCentreX(), dial.getCentreY(), radius, radius, 0.0f, angle(from),
                     angle(to), true);
  g.setColour(colour);
  g.strokePath(path, juce::PathStrokeType(kStroke, juce::PathStrokeType::curved,
                                          juce::PathStrokeType::rounded));
}

void LookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                                   float position, float start_angle, float end_angle,
                                   juce::Slider& slider) {
  const auto dial = juce::Rectangle<int>(x, y, width, height).toFloat();
  const juce::Slider::RotaryParameters travel{start_angle, end_angle, true};
  DrawArc(g, dial, 0, travel, 0.0f, 1.0f, kTrack);
  if (position > 0.0f)
    DrawArc(g, dial, 0, travel, 0.0f, position,
            slider.findColour(juce::Slider::rotarySliderFillColourId));

  // Clear of the rings the sources draw.
  const auto centre = dial.getCentre();
  const float cap = dial.getWidth() / 2.0f - 4.0f * kStroke;
  g.setColour(slider.isMouseOverOrDragging() ? kCap.darker(0.06f) : kCap);
  g.fillEllipse(juce::Rectangle<float>(2.0f * cap, 2.0f * cap).withCentre(centre));
  const float angle = juce::jmap(position, start_angle, end_angle);
  g.setColour(kInk);
  g.drawLine({centre.getPointOnCircumference(cap * 0.35f, angle),
              centre.getPointOnCircumference(cap * 0.8f, angle)},
             kStroke);
}

}  // namespace moono::look
