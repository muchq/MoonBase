#include "domains/media/apps/moono/look.h"

#include <cmath>

namespace moono::look {
namespace {

struct Finish {
  juce::Colour chassis;
  juce::Colour card;
  juce::Colour well;
  juce::Colour key;
  juce::Colour lit;  // A key held down.
  juce::Colour cap;
  float gloss;
  float sharpness;
  float grain;
  float dome;
};

const Finish& FinishOf(Material material) {
  static const Finish kEnamel{.chassis = juce::Colour(0xffcdc6e8),
                              .card = juce::Colour(0xfff5f3fb),
                              .well = juce::Colour(0xffe6e2f2),
                              .key = juce::Colour(0xfffaf9fe),
                              .lit = juce::Colour(0xffe3ecfd),
                              .cap = juce::Colour(0xfffaf9ff),
                              .gloss = 0.6f,
                              .sharpness = 40.0f,
                              .grain = 0.0f,
                              .dome = 0.35f};
  static const Finish kGlass{.chassis = juce::Colour(0x8cffffff),
                             .card = juce::Colour(0xb8ffffff),
                             .well = juce::Colour(0x4dd8d2ee),
                             .key = juce::Colour(0xa6ffffff),
                             .lit = juce::Colour(0xb3dfeaff),
                             .cap = juce::Colour(0xe6f7f5ff),
                             .gloss = 1.0f,
                             .sharpness = 70.0f,
                             .grain = 0.0f,
                             .dome = 0.6f};
  static const Finish kMetal{.chassis = juce::Colour(0xffa9a5bd),
                             .card = juce::Colour(0xffe9e8f0),
                             .well = juce::Colour(0xffd3d1df),
                             .key = juce::Colour(0xfff0eff6),
                             .lit = juce::Colour(0xffdde7fa),
                             .cap = juce::Colour(0xffdcdae6),
                             .gloss = 0.5f,
                             .sharpness = 14.0f,
                             .grain = 0.03f,
                             .dome = 0.0f};
  switch (material) {
    case Material::kEnamel:
      return kEnamel;
    case Material::kGlass:
      return kGlass;
    case Material::kMetal:
      return kMetal;
  }
  return kEnamel;
}

}  // namespace

Art::Art() {
  const auto whole =
      juce::ImageFileFormat::loadFrom(MoonoAssets::data_SpacePlanet_png,
                                      static_cast<size_t>(MoonoAssets::data_SpacePlanet_pngSize));
  // Halved, since drawing it at a tenth of its size would skip pixels.
  planet_ = whole.rescaled(whole.getWidth() / 2, whole.getHeight() / 2,
                           juce::Graphics::highResamplingQuality);
}

const juce::Image& Art::Backdrop(const Layout& layout) {
  if (backdrop_.isValid() && layout_ == layout) return backdrop_;
  layout_ = layout;
  const Finish& finish = FinishOf(material_);
  const auto nebula = juce::ImageFileFormat::loadFrom(
      MoonoAssets::data_SpaceDay_jpg, static_cast<size_t>(MoonoAssets::data_SpaceDay_jpgSize));
  const auto paint_nebula = [&](juce::Image& canvas, const juce::Image& picture) {
    juce::Graphics g(canvas);
    g.addTransform(juce::AffineTransform::scale(kScale));
    g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
    // The nebula is upright, for a phone. Lay it on its side.
    const auto size = layout.editor.toFloat();
    const float scale = size.getHeight() / static_cast<float>(picture.getWidth());
    const float length = scale * static_cast<float>(picture.getHeight());
    g.drawImageTransformed(picture,
                           juce::AffineTransform::scale(scale)
                               .rotated(-juce::MathConstants<float>::halfPi)
                               .translated((size.getWidth() - length) / 2.0f, size.getHeight()));
  };
  auto sky = Canvas(layout.editor.getWidth(), layout.editor.getHeight());
  paint_nebula(sky, nebula);
  backdrop_ = Canvas(layout.editor.getWidth(), layout.editor.getHeight());
  // Frosted, wherever the panel lets it through.
  const auto smaller = [&](int width) {
    return std::pair(width, width * nebula.getHeight() / nebula.getWidth());
  };
  const auto [w, h] = smaller(12);
  const auto [wide, high] = smaller(96);
  paint_nebula(backdrop_, nebula.rescaled(w, h, juce::Graphics::highResamplingQuality)
                              .rescaled(wide, high, juce::Graphics::highResamplingQuality));

  Draw(backdrop_, {.area = layout.editor.toFloat(),
                   .corner = 0.0f,
                   .bevel = 3.0f,
                   .face = finish.chassis,
                   .gloss = finish.gloss,
                   .sharpness = finish.sharpness,
                   .grain = finish.grain * 1.6f});
  const Block window{.area = layout.window.toFloat(), .corner = 2.0f * kGrid};
  const Block frame{.area = window.area.expanded(5.0f),
                    .corner = window.corner + 5.0f,
                    .bevel = 2.5f,
                    .face = finish.card,
                    .gloss = finish.gloss,
                    .sharpness = finish.sharpness,
                    .grain = finish.grain};
  DrawTall(backdrop_, frame, 2.0f, 0.4f);
  for (const auto& area : layout.cards)
    DrawTall(backdrop_,
             {.area = area.toFloat(),
              .corner = 2.0f * kGrid,
              .bevel = 2.5f,
              .face = finish.card,
              .gloss = finish.gloss,
              .sharpness = finish.sharpness,
              .grain = finish.grain},
             2.0f, 0.4f);

  const auto pixels = (layout.window.toFloat() * kScale).toNearestInt();
  glass_ = Canvas(layout.window.getWidth(), layout.window.getHeight());
  const Block pane{.area = window.area.withZeroOrigin(), .corner = window.corner};
  DrawShade(glass_, pane, 7.0f, 0.55f);
  juce::Image::BitmapData panel(backdrop_, juce::Image::BitmapData::readWrite);
  juce::Image::BitmapData behind(sky, juce::Image::BitmapData::readOnly);
  juce::Image::BitmapData glass(glass_, juce::Image::BitmapData::readWrite);
  const auto at = [](const juce::Image::BitmapData& data, int x, int y) {
    return reinterpret_cast<juce::PixelARGB*>(data.getPixelPointer(x, y));
  };
  for (int y = 0; y < pixels.getHeight(); ++y) {
    const float down = static_cast<float>(y) / static_cast<float>(pixels.getHeight());
    const auto shine = juce::Colours::white.withAlpha(0.16f * (1.0f - down)).getPixelARGB();
    for (int x = 0; x < pixels.getWidth(); ++x) {
      auto* const over = at(glass, x, y);
      auto* const under = at(panel, pixels.getX() + x, pixels.getY() + y);
      // Two slanted reflections, fading as they go down.
      const float along = (static_cast<float>(x) + 0.6f * static_cast<float>(y)) /
                          static_cast<float>(pixels.getWidth());
      if ((along > 0.14f && along < 0.27f) || (along > 0.29f && along < 0.315f)) over->blend(shine);
      // The panel shows round the corners, over anything that moves.
      const auto open = static_cast<juce::uint32>(std::lround(255.0f * Coverage(pane, x, y)));
      over->blend(*under, 255 - open);
      under->blend(*at(behind, pixels.getX() + x, pixels.getY() + y), open);
    }
  }
  return backdrop_;
}

template <typename Make>
const juce::Image& Art::Once(Part part, Make make) {
  auto& picture = parts_[part];
  if (picture.isNull()) {
    picture = Canvas(std::get<0>(part), std::get<1>(part));
    make(picture, FinishOf(material_));
  }
  return picture;
}

const juce::Image& Art::Dial(int size) {
  return Once({size, size, 0}, [&](juce::Image& canvas, const Finish& finish) {
    const auto whole = juce::Rectangle<int>(size, size).toFloat();
    const Block well{.area = whole.reduced(0.5f),
                     .corner = whole.getWidth(),
                     .bevel = 1.5f,
                     .sunk = true,
                     .face = finish.well,
                     .gloss = finish.gloss};
    Draw(canvas, well);
    DrawShade(canvas, well, 2.5f, 0.22f);
    // Clear of the rings the sources draw.
    const float reach = 4.0f * kStroke;
    DrawTall(canvas,
             {.area = whole.reduced(reach),
              .corner = whole.getWidth(),
              .bevel = 4.0f,
              .dome = finish.dome,
              .face = finish.cap,
              .gloss = finish.gloss,
              .sharpness = finish.sharpness,
              .grain = finish.grain * 3.0f,
              .spun = true},
             2.5f, 0.5f);
  });
}

const juce::Image& Art::Key(int width, int height, bool down) {
  return Once({width, height, down ? 1u : 2u}, [&](juce::Image& canvas, const Finish& finish) {
    const auto whole = juce::Rectangle<int>(width, height).toFloat();
    Block key{.area = whole.withSizeKeepingCentre(whole.getWidth() - 6.0f, 4.5f * kGrid),
              .corner = 6.0f,
              .bevel = 2.0f,
              .face = finish.key,
              .gloss = finish.gloss,
              .sharpness = finish.sharpness,
              .grain = finish.grain};
    if (down) {
      key.area = key.area.translated(0.0f, 1.5f);
      key.sunk = true;
      key.bevel = 1.5f;
      key.face = finish.lit;
      Draw(canvas, key);
      DrawShade(canvas, key, 3.0f, 0.3f);
    } else {
      DrawTall(canvas, key, 2.5f, 0.5f, 0.9f);
    }
  });
}

const juce::Image& Art::Handle(int width, int height, juce::Colour colour) {
  return Once({width, height, colour.getARGB()}, [&](juce::Image& canvas, const Finish& finish) {
    const auto whole = juce::Rectangle<int>(width, height).toFloat();
    DrawTall(canvas,
             {.area = whole.reduced(2.0f, 0.0f).withTrimmedBottom(4.0f),
              .corner = whole.getHeight(),
              .bevel = 5.0f,
              .face = colour,
              .gloss = finish.gloss,
              .sharpness = finish.sharpness},
             2.0f, 0.5f, 0.9f);
  });
}

void Art::Use(Material material) {
  material_ = material;
  backdrop_ = {};
  parts_.clear();
}

void Place(juce::Graphics& g, const juce::Image& picture, juce::Rectangle<int> area) {
  g.setOpacity(1.0f);
  g.drawImage(picture, area.toFloat());
}

juce::Font Type() {
  const juce::SharedResourcePointer<Inter> inter;
  return juce::Font(juce::FontOptions(inter->typeface).withPointHeight(kTextSize));
}

void DrawArc(juce::Graphics& g, juce::Rectangle<float> dial, int ring,
             juce::Slider::RotaryParameters travel, float from, float to, juce::Colour colour,
             bool lit) {
  const float radius =
      dial.getWidth() / 2.0f - kStroke - static_cast<float>(ring) * (kStroke + 1.0f);
  const auto angle = [&](float position) {
    return juce::jmap(position, travel.startAngleRadians, travel.endAngleRadians);
  };
  juce::Path path;
  path.addCentredArc(dial.getCentreX(), dial.getCentreY(), radius, radius, 0.0f, angle(from),
                     angle(to), true);
  const auto stroke = [&](float width) {
    g.strokePath(path, juce::PathStrokeType(width, juce::PathStrokeType::curved,
                                            juce::PathStrokeType::rounded));
  };
  if (lit) {  // It glows a little on what is round it.
    g.setColour(colour.withMultipliedAlpha(0.18f));
    stroke(2.4f * kStroke);
  }
  g.setColour(colour);
  stroke(kStroke);
}

void LookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                                   float position, float start_angle, float end_angle,
                                   juce::Slider& slider) {
  const juce::Rectangle<int> area(x, y, width, height);
  const auto dial = area.toFloat();
  const juce::Slider::RotaryParameters travel{start_angle, end_angle, true};
  Place(g, art_->Dial(width), area);
  DrawArc(g, dial, 0, travel, 0.0f, 1.0f, kTrack, false);
  if (position > 0.0f)
    DrawArc(g, dial, 0, travel, 0.0f, position,
            slider.findColour(juce::Slider::rotarySliderFillColourId));

  const auto centre = dial.getCentre();
  const float cap = dial.getWidth() / 2.0f - 4.0f * kStroke;
  if (slider.isMouseOverOrDragging()) {
    g.setColour(kInk.withAlpha(0.06f));
    g.fillEllipse(juce::Rectangle<float>(2.0f * cap, 2.0f * cap).withCentre(centre));
  }
  // A groove. It turns, and the light on its far side doesn't.
  const float angle = juce::jmap(position, start_angle, end_angle);
  const auto groove = [&](juce::Point<float> shift, juce::Colour colour) {
    g.setColour(colour);
    g.drawLine({centre.getPointOnCircumference(cap * 0.3f, angle) + shift,
                centre.getPointOnCircumference(cap * 0.85f, angle) + shift},
               kStroke);
  };
  groove({0.7f, 0.9f}, juce::Colours::white);
  groove({}, kInk);
}

}  // namespace moono::look
