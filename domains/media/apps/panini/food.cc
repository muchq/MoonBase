#include "domains/media/apps/panini/food.h"

#include <algorithm>
#include <initializer_list>

namespace panini {
namespace {

const juce::Colour kInk{0xff2b1a12};
const juce::Colour kDim{0xffcfc3b4};  // What a sleeping one fades to.
const juce::Colour kBlush{0xffee7f72};

}  // namespace

void DrawFood(juce::Graphics& g, size_t food, juce::Point<float> foot, float tall,
              const Pose& pose) {
  // Drawn 100 tall, with its foot at the origin and up as less.
  const float scale = tall / 100.0f;
  const auto place = [&](float wide) {
    return juce::AffineTransform::scale(scale * wide, scale).rotated(pose.turn).translated(foot);
  };
  // Its face widens less.
  const auto body = place(pose.wide), face = place(0.6f + 0.4f * std::min(pose.wide, 1.2f));
  const auto fill = [&](const juce::Path& path, juce::Colour colour,
                        const juce::AffineTransform& at) {
    g.setColour(pose.asleep ? colour.interpolatedWith(kDim, 0.55f) : colour);
    g.fillPath(path, at);
  };
  const auto blob = [&](juce::Colour colour, float x, float y, float wide, float high,
                        float turn = 0.0f) {
    juce::Path path;
    path.addEllipse(-wide / 2.0f, -high / 2.0f, wide, high);
    path.applyTransform(juce::AffineTransform::rotation(turn).translated(x, y));
    fill(path, colour, body);
  };
  const auto shape = [](std::initializer_list<juce::Point<float>> curve) {
    juce::Path path;
    const auto* const p = curve.begin();
    path.startNewSubPath(p[0]);
    for (size_t i = 1; i + 1 < curve.size(); i += 2) path.quadraticTo(p[i], p[i + 1]);
    path.closeSubPath();
    return path;
  };
  const auto line = [&](juce::Path path, juce::Colour colour, float thick,
                        const juce::AffineTransform& at) {
    juce::Path stroke;
    juce::PathStrokeType(thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)
        .createStrokedPath(stroke, path);
    fill(stroke, colour, at);
  };
  const auto colour = kFoods[food].colour;
  float eyes = -40.0f, apart = 12.0f;

  switch (food) {
    case 0:  // With the knot that it is tied by.
      blob(colour.darker(0.1f), 0.0f, -78.0f, 26.0f, 22.0f);
      blob(colour.darker(0.14f), 0.0f, -37.0f, 96.0f, 75.0f);
      blob(colour, -2.0f, -39.5f, 89.0f, 69.0f);
      blob(juce::Colour(0xfffaf6ea), -22.0f, -58.0f, 26.0f, 12.0f, -0.5f);
      break;
    case 1: {
      blob(colour.darker(0.25f), 0.0f, -36.0f, 88.0f, 72.0f);
      blob(colour, -2.0f, -38.0f, 82.0f, 66.0f);
      blob(colour.brighter(0.5f), -23.0f, -56.0f, 20.0f, 9.0f, -0.6f);
      juce::Path leaves;
      leaves.addStar({0.0f, -69.0f}, 5, 6.0f, 23.0f, 0.3f);
      leaves.applyTransform(juce::AffineTransform::scale(1.0f, 0.55f, 0.0f, -69.0f));
      fill(leaves, juce::Colour(0xff3f7f35), body);
      juce::Path stem;
      stem.startNewSubPath(0.0f, -70.0f);
      stem.quadraticTo(1.0f, -80.0f, 7.0f, -85.0f);
      line(stem, juce::Colour(0xff3f7f35), 5.0f, body);
      break;
    }
    case 2: {
      const auto leaf = shape({{0.0f, 0.0f},
                               {-44.0f, -20.0f},
                               {-32.0f, -56.0f},
                               {-22.0f, -84.0f},
                               {4.0f, -103.0f},
                               {30.0f, -82.0f},
                               {34.0f, -54.0f},
                               {42.0f, -18.0f},
                               {0.0f, 0.0f}});
      fill(leaf, colour.darker(0.25f), body);
      fill(leaf, colour, juce::AffineTransform::scale(0.9f, 0.92f, -4.0f, -40.0f).followedBy(body));
      juce::Path veins;
      veins.startNewSubPath(0.0f, -4.0f);
      veins.quadraticTo(-3.0f, -50.0f, 3.0f, -94.0f);
      for (float y : {-66.0f, -80.0f})
        for (float side : {-1.0f, 1.0f}) {
          veins.startNewSubPath(0.0f, y + 8.0f);
          veins.quadraticTo(8.0f * side, y + 2.0f, 17.0f * side, y - 1.0f);
        }
      line(veins, colour.brighter(0.45f), 2.2f, body);
      eyes = -38.0f;
      break;
    }
    default: {
      // On a stick, through its pimento.
      juce::Path stick;
      stick.startNewSubPath(4.0f, -50.0f);
      stick.lineTo(16.0f, -92.0f);
      line(stick, juce::Colour(0xffc99a5b), 4.0f, body);
      blob(juce::Colour(0xffd23b2a), 16.0f, -92.0f, 11.0f, 11.0f);
      blob(colour.darker(0.3f), 0.0f, -29.0f, 68.0f, 58.0f);
      blob(colour, -1.5f, -31.0f, 62.0f, 52.0f);
      blob(juce::Colour(0xffd23b2a), 5.0f, -52.0f, 22.0f, 10.0f, 0.1f);
      blob(colour.brighter(0.6f), -18.0f, -44.0f, 13.0f, 7.0f, -0.6f);
      eyes = -32.0f, apart = 10.5f;
    }
  }

  const float middle = 5.0f * pose.look;
  const auto dot = [&](juce::Colour with, float x, float y, float wide, float high) {
    juce::Path path;
    path.addEllipse(x - wide / 2.0f, y - high / 2.0f, wide, high);
    fill(path, with, face);
  };
  for (float side : {-1.0f, 1.0f}) {
    const float x = middle + side * apart;
    dot(kBlush.withAlpha(0.75f), x + side * 7.0f, eyes + 9.0f, 10.0f, 6.0f);
    if (pose.asleep || pose.blink) {
      juce::Path lid;
      lid.startNewSubPath(x - 5.0f, eyes);
      lid.quadraticTo(x, eyes + 4.0f, x + 5.0f, eyes);
      line(lid, kInk, 2.6f, face);
    } else {
      dot(kInk, x, eyes, 9.0f, 10.0f);
      dot(juce::Colour(0xfff6f2ea), x + 1.6f, eyes - 2.2f, 3.4f, 3.4f);
    }
  }
  const float open = pose.asleep ? 0.0f : std::clamp(pose.sing, 0.0f, 1.0f);
  if (open > 0.05f) {
    dot(kInk, middle, eyes + 11.0f + 2.0f * open, 8.0f + 3.0f * open, 3.0f + 11.0f * open);
    dot(kBlush, middle, eyes + 12.5f + 5.0f * open, 6.0f * open, 4.0f * open);
  } else {
    juce::Path smile;
    smile.startNewSubPath(middle - 5.0f, eyes + 8.0f);
    smile.quadraticTo(middle, eyes + 13.0f, middle + 5.0f, eyes + 8.0f);
    line(smile, kInk, 2.4f, face);
  }
}

void DrawBread(juce::Graphics& g, juce::Rectangle<float> area, bool on_left) {
  const float corner = 0.45f * area.getWidth();
  const juce::Colour crust(0xffb8752f), crumb(0xfff3dfb4);
  g.setColour(kInk.withAlpha(0.2f));
  g.fillRoundedRectangle(area.translated(0.05f * area.getWidth(), 0.05f * area.getWidth()), corner);
  juce::Path half;
  half.addRoundedRectangle(area, corner);
  const float outside = on_left ? area.getX() : area.getRight();
  const float inside = on_left ? area.getRight() : area.getX();
  g.setGradientFill(
      {crust.darker(0.25f), outside, 0.0f, crust.brighter(0.25f), inside, 0.0f, false});
  g.fillPath(half);
  const juce::Graphics::ScopedSaveState saved(g);
  g.reduceClipRegion(half);
  // From the press.
  g.setColour(juce::Colour(0xff5a3216).withAlpha(0.75f));
  const float wide = area.getWidth(), lean = on_left ? 0.35f * wide : -0.35f * wide;
  for (float y = area.getY() + 0.5f * wide; y < area.getBottom(); y += 0.95f * wide)
    g.drawLine(area.getX(), y + lean, area.getRight(), y - lean, 0.2f * wide);
  g.setColour(crumb);
  g.fillRect(juce::Rectangle<float>(0.26f * wide, area.getHeight())
                 .withPosition(on_left ? inside - 0.26f * wide : inside, area.getY()));
}

void DrawCheese(juce::Graphics& g, const juce::Path& path, float thick) {
  const auto stroke = [&](juce::Colour colour, float width, float up) {
    g.setColour(colour);
    g.strokePath(
        path,
        juce::PathStrokeType(width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
        juce::AffineTransform::translation(0.0f, -up));
  };
  stroke(juce::Colour(0xff8f4f12), thick, 0.0f);
  stroke(juce::Colour(0xfff4b63c), 0.68f * thick, 0.02f * thick);
  stroke(juce::Colour(0xfffae3a0), 0.18f * thick, 0.17f * thick);
}

}  // namespace panini
