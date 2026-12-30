#include "domains/media/libs/audio/app/icon.h"

namespace audio {

juce::Image IconOf(const Editor& editor, int size) {
  // As Apple's template has it: a square of 824 with round corners, on 1024.
  constexpr int kSide = 412;
  constexpr float kWhole = 512.0f, kEdge = (kWhole - kSide) / 2.0f, kCorner = 92.0f;
  const juce::Rectangle<int> square{kSide, kSide};
  auto& backdrop = editor.backdrop();
  juce::Image icon(juce::Image::ARGB, size, size, true);
  juce::Graphics g(icon);
  g.addTransform(
      juce::AffineTransform::translation(kEdge, kEdge).scaled(static_cast<float>(size) / kWhole));
  g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
  juce::Path shape;
  shape.addRoundedRectangle(square, kCorner);
  // Not its edges, which are square.
  constexpr int kRim = 24;
  const auto larger = juce::Rectangle<int>(kSide + 2 * kRim, kSide + 2 * kRim);
  auto material =
      juce::FillType(backdrop.PageFor({larger, larger, {}, {}}).panel,
                     juce::AffineTransform::scale(1.0f / look::kScale).translated(-kRim, -kRim));
  g.setFillType(material);
  g.fillPath(shape);
  g.setColour(backdrop.theme().ink);
  editor.mark()(g, square.reduced(kSide / 5));
  return icon;
}

}  // namespace audio
