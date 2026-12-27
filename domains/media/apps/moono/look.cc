#include "domains/media/apps/moono/look.h"

namespace moono::look {

Art::Art() {
  const auto whole =
      juce::ImageFileFormat::loadFrom(MoonoAssets::data_SpacePlanet_png,
                                      static_cast<size_t>(MoonoAssets::data_SpacePlanet_pngSize));
  // Halved, since drawing it at a tenth of its size would skip pixels.
  planet_ = whole.rescaled(whole.getWidth() / 2, whole.getHeight() / 2,
                           juce::Graphics::highResamplingQuality);
}

const juce::Image& Art::Backdrop(juce::Rectangle<int> editor, int scene_height) {
  const auto pixels = editor * 2;
  if (backdrop_.getBounds() == pixels) return backdrop_;
  const auto nebula = juce::ImageFileFormat::loadFrom(
      MoonoAssets::data_SpaceDay_jpg, static_cast<size_t>(MoonoAssets::data_SpaceDay_jpgSize));
  backdrop_ = juce::Image(juce::Image::RGB, pixels.getWidth(), pixels.getHeight(), true);
  juce::Graphics g(backdrop_);
  g.addTransform(juce::AffineTransform::scale(2.0f));
  g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
  // The nebula is upright, for a phone. Lay it on its side.
  const auto size = editor.toFloat();
  const float scale = size.getHeight() / static_cast<float>(nebula.getWidth());
  const float length = scale * static_cast<float>(nebula.getHeight());
  g.drawImageTransformed(nebula,
                         juce::AffineTransform::scale(scale)
                             .rotated(-juce::MathConstants<float>::halfPi)
                             .translated((size.getWidth() - length) / 2.0f, size.getHeight()));
  g.setColour(kMist);
  g.fillRect(editor.withTrimmedTop(scene_height));
  return backdrop_;
}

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
