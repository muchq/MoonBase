#include "domains/media/apps/belfry/poster.h"

#include <algorithm>
#include <cmath>
#include <memory>

#include "domains/media/apps/belfry/night.h"
#include "domains/media/libs/audio/ui/look.h"

namespace belfry {
namespace {

constexpr float kTwoPi = juce::MathConstants<float>::twoPi;
const juce::Colour kFur{0xff6d4a86}, kSkin{0xffe79ab0}, kWing{0xff3c2552};

struct Scenery {
  const juce::Image moon = audio::MoonPicture(220, kParchment, juce::Colour(0xff6a4a7a), 1.0f);
};

juce::Path Arch(juce::Rectangle<float> area) {
  const float spring = area.getY() + 0.42f * area.getHeight();
  juce::Path arch;
  arch.startNewSubPath(area.getBottomLeft());
  arch.lineTo(area.getX(), spring);
  arch.quadraticTo(area.getX(), area.getY() + 0.1f * area.getHeight(), area.getCentreX(),
                   area.getY());
  arch.quadraticTo(area.getRight(), area.getY() + 0.1f * area.getHeight(), area.getRight(), spring);
  arch.lineTo(area.getBottomRight());
  arch.closeSubPath();
  return arch;
}

juce::Rectangle<float> Round(float x, float y, float width, float height) {
  return juce::Rectangle<float>(width, height).withCentre({x, y});
}

// Hanging by its feet from the point, `size` long. `covered` goes to 1 as it puts its wings over
// its ears, and `shut` as it shuts its eyes.
void DrawHanging(juce::Graphics& g, juce::Point<float> from, float size, float angle, float covered,
                 float shut, juce::Point<float> looks) {
  const juce::Graphics::ScopedSaveState state(g);
  g.addTransform(juce::AffineTransform::scale(size).rotated(angle).translated(from));
  g.setColour(kFur.darker(0.6f));
  for (float side : {-1.0f, 1.0f}) g.drawLine(0.07f * side, -0.01f, 0.06f * side, 0.14f, 0.035f);
  // Its ears are lowest.
  for (float side : {-1.0f, 1.0f}) {
    const auto ear = [&](float grow) {
      juce::Path path;
      path.startNewSubPath(side * (0.07f + grow), 0.74f);
      path.quadraticTo(side * 0.13f, 1.0f - 1.6f * grow, side * (0.27f - 1.2f * grow),
                       1.02f - 2.0f * grow);
      path.quadraticTo(side * (0.33f - grow), 0.84f, side * (0.25f - grow), 0.66f);
      path.closeSubPath();
      return path;
    };
    g.setColour(kFur);
    g.fillPath(ear(0.0f));
    g.setColour(kSkin);
    g.fillPath(ear(0.035f));
  }
  g.setColour(kFur);
  g.fillEllipse(Round(0.0f, 0.35f, 0.36f, 0.5f));
  g.fillEllipse(Round(0.0f, 0.66f, 0.54f, 0.42f));
  g.setColour(kFur.brighter(0.35f));
  g.fillEllipse(Round(0.0f, 0.33f, 0.2f, 0.3f));
  // Its face, the other way up.
  for (float side : {-1.0f, 1.0f}) {
    const auto eye = Round(0.12f * side, 0.68f, 0.17f, 0.17f * (1.0f - 0.92f * shut));
    g.setColour(shut > 0.7f ? kInk : kParchment);
    g.fillEllipse(eye);
    if (shut > 0.7f) continue;
    const juce::Graphics::ScopedSaveState within(g);
    juce::Path lid;
    lid.addEllipse(eye);
    g.reduceClipRegion(lid);
    g.setColour(kInk);
    g.fillEllipse(Round(0.12f * side + 0.025f * looks.x, 0.68f + 0.025f * looks.y, 0.1f, 0.1f));
    g.setColour(juce::Colours::white);
    g.fillEllipse(Round(0.105f * side + 0.025f * looks.x, 0.655f + 0.025f * looks.y, 0.03f, 0.03f));
  }
  g.setColour(kSkin);
  g.fillEllipse(Round(0.0f, 0.6f, 0.07f, 0.045f));
  juce::Path smile;
  smile.startNewSubPath(-0.08f, 0.55f);
  smile.quadraticTo(0.0f, 0.5f - 0.02f * covered, 0.08f, 0.55f);
  g.setColour(kInk);
  g.strokePath(smile, juce::PathStrokeType(0.016f, juce::PathStrokeType::curved,
                                           juce::PathStrokeType::rounded));
  g.setColour(juce::Colours::white);
  for (float side : {-1.0f, 1.0f})
    g.fillPath([&] {
      juce::Path fang;
      fang.addTriangle(0.03f * side, 0.532f, 0.058f * side, 0.538f, 0.042f * side, 0.578f);
      return fang;
    }());
  // Folded round it, or up over its ears.
  for (float side : {-1.0f, 1.0f}) {
    const auto at = [&](float x, float y, float to_x, float to_y) {
      return juce::Point<float>(side * std::lerp(x, to_x, covered), std::lerp(y, to_y, covered));
    };
    juce::Path wing;
    wing.startNewSubPath(at(0.12f, 0.17f, 0.12f, 0.17f));
    wing.quadraticTo(at(0.31f, 0.2f, 0.42f, 0.3f), at(0.27f, 0.5f, 0.4f, 0.7f));
    wing.quadraticTo(at(0.2f, 0.56f, 0.4f, 0.98f), at(0.09f, 0.5f, 0.2f, 0.94f));
    wing.quadraticTo(at(0.13f, 0.45f, 0.24f, 0.84f), at(0.06f, 0.42f, 0.22f, 0.74f));
    wing.quadraticTo(at(0.1f, 0.35f, 0.26f, 0.55f), at(0.04f, 0.27f, 0.14f, 0.42f));
    wing.closeSubPath();
    g.setColour(kWing);
    g.fillPath(wing);
    g.setColour(kFur.withAlpha(0.7f));
    g.strokePath(wing, juce::PathStrokeType(0.012f));
  }
}

}  // namespace

audio::Poster AboutPoster() {
  return {
      "Bats included.",
      [scenery = juce::SharedResourcePointer<Scenery>(), halo = std::make_shared<audio::Halo>()](
          juce::Graphics& g, juce::Rectangle<float> window, const audio::Moment& now) {
        const auto whole = audio::Stage(window);
        const auto stage = whole.reduced(0.05f * whole.getWidth(), 0.0f);
        const float size = stage.getHeight();
        const auto opening = Arch(stage.expanded(0.0f, 0.06f * size));
        const float rung = std::exp(-now.poked / 1.6f);
        {
          const juce::Graphics::ScopedSaveState state(g);
          g.reduceClipRegion(opening);
          DrawSky(g, opening.getBounds());
          audio::DrawStars(g, opening.getBounds().withHeight(0.6f * size), now,
                           kParchment.withAlpha(0.8f));
          const auto moon = stage.getRelativePoint(0.68f, 0.5f) - now.lean * 5.0f;
          halo->Draw(g, moon, 0.5f * size, kParchment.withAlpha(0.45f));
          g.setOpacity(1.0f);
          g.drawImage(scenery->moon,
                      juce::Rectangle<float>(0.5f * size, 0.5f * size).withCentre(moon));
          // A few that are always about, and the rest once the bell has gone.
          juce::Random random(5);
          for (int i = 0; i < 34; ++i) {
            const float turn = random.nextFloat(), far = random.nextFloat();
            const float pace = random.nextFloat(), wide = random.nextFloat();
            const bool about = i < 7;
            const float t = about ? now.seconds : now.poked;
            if (!about && t > 3.0f) continue;
            const float angle = kTwoPi * (turn + (0.03f + 0.04f * pace) * t);
            const float out = about ? 0.22f + 0.2f * far : 0.1f + (0.25f + 0.35f * far) * t;
            const auto at =
                moon + juce::Point<float>(std::cos(angle), 0.8f * std::sin(angle)) * (out * size) -
                now.lean * (4.0f + 10.0f * far);
            auto bat = BatPath(std::sin(kTwoPi * ((2.0f + 1.5f * pace) * now.seconds + turn)));
            g.setColour(kInk.withAlpha(about ? 0.9f : std::min(1.0f, 3.0f - t)));
            g.fillPath(bat,
                       juce::AffineTransform::scale((0.05f + 0.07f * wide) * size).translated(at));
          }
          g.setColour(kInk);
          g.fillRect(stage.withY(stage.getRelativePoint(0.0f, 0.02f).y)
                         .withHeight(0.045f * size)
                         .expanded(0.1f * size, 0.0f));
          const float idle = 0.05f * std::sin(1.3f * now.seconds);
          const auto hangs = [&](float x) { return stage.getRelativePoint(x, 0.06f); };
          DrawBell(g, hangs(0.27f), 0.45f * size,
                   idle + 0.5f * rung * std::sin(kTwoPi * 0.9f * now.poked));
          const float covered =
              std::clamp(3.0f * (rung - 0.12f), 0.0f, 1.0f) * audio::Arrive(now.poked, 0.2f);
          // It blinks every few seconds, which the installer's picture is not one of.
          const float blink = std::fmod(now.seconds + 2.0f, 4.7f) < 0.14f ? 1.0f : 0.0f;
          DrawHanging(g, hangs(0.7f), 0.66f * size, 0.8f * idle + 0.03f * now.lean.x, covered,
                      std::max(covered, blink), now.lean);
        }
        g.setColour(juce::Colour(0xff564664));
        g.strokePath(opening, juce::PathStrokeType(0.045f * size));
        g.setColour(juce::Colours::black.withAlpha(0.35f));
        g.strokePath(opening, juce::PathStrokeType(0.012f * size));
      }};
}

}  // namespace belfry
