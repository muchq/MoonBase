#include "domains/media/apps/moonquake/poster.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

namespace moonquake {
namespace {

constexpr float kTwoPi = juce::MathConstants<float>::twoPi;
constexpr float kEvery = 2.4f;  // Seconds from one kick to the next.
const juce::Colour kHot{0xffff8a4a};

// A kick, falling in pitch as it dies away: -1..1.
float Kick(float seconds) {
  if (seconds < 0.0f) return 0.0f;
  return std::sin(kTwoPi * (9.0f * seconds + 2.4f * (1.0f - std::exp(-seconds / 0.06f)))) *
         std::exp(-seconds / 0.32f);
}

}  // namespace

audio::Poster AboutPoster() {
  const auto moon = std::make_shared<juce::Image>();
  const auto halo = std::make_shared<audio::Halo>();
  return {"One small step. One very large kick.",
          [moon, halo](juce::Graphics& g, juce::Rectangle<float> window, const audio::Moment& now) {
            const auto stage = audio::Stage(window).translated(0.0f, -0.05f * window.getHeight());
            if (moon->isNull())
              *moon = audio::MoonPicture(juce::roundToInt(0.62f * stage.getWidth()),
                                         juce::Colour(0xfff4efff), juce::Colour(0xff191744), 0.55f);
            const float width = window.getWidth(), height = window.getHeight();
            juce::ColourGradient dusk(juce::Colour(0xff090a24), 0.0f, window.getY(),
                                      juce::Colour(0xff7d5fa8), 0.0f, window.getBottom(), false);
            dusk.addColour(0.5, juce::Colour(0xff25235e));
            g.setGradientFill(dusk);
            g.fillRect(window);
            audio::DrawStars(g, window.withTrimmedBottom(0.2f * window.getHeight()), now,
                             juce::Colours::white);
            const float since = std::min(std::fmod(now.seconds + kEvery - 0.8f, kEvery), now.poked);
            const float hit = std::exp(-since / 0.25f);
            const float radius =
                0.31f * stage.getWidth() * (0.86f + 0.14f * audio::Arrive(now.seconds, 1.2f));
            const auto middle =
                stage.getCentre() - now.lean * 12.0f + juce::Point<float>(9.0f, 4.0f) * Kick(since);

            for (int ring = 0; ring < 4; ++ring) {
              const float t = since - 0.11f * static_cast<float>(ring);
              if (t < 0.0f) continue;
              const float out = radius * (1.0f + 1.5f * audio::Arrive(t, 2.0f));
              const float left = std::max(0.0f, 1.0f - t / 1.7f);
              g.setColour(juce::Colour(0xffb7a8ff).withAlpha(0.6f * left * left));
              g.drawEllipse(juce::Rectangle(2.0f * out, 2.0f * out).withCentre(middle),
                            1.0f + 4.0f * left);
            }
            halo->Draw(g, middle, 0.58f * stage.getWidth(),
                       juce::Colour(0xffa99bff).withAlpha(0.75f), 0.6f + 0.4f * hit);
            g.setOpacity(1.0f);
            g.drawImage(*moon, juce::Rectangle(2.0f * radius, 2.0f * radius).withCentre(middle));

            // It is hot inside, and each kick shows more of it.
            juce::Path crack;
            const auto at = [&](float x, float y) { return middle + juce::Point(x, y) * radius; };
            crack.startNewSubPath(at(0.24f, -0.97f));
            for (const auto& [x, y] : {std::pair{0.1f, -0.7f},
                                       {0.22f, -0.55f},
                                       {0.0f, -0.28f},
                                       {0.3f, -0.08f},
                                       {0.44f, 0.08f},
                                       {0.27f, 0.3f},
                                       {0.34f, 0.52f},
                                       {0.12f, 0.98f}})
              crack.lineTo(at(x, y));
            for (const auto& [ax, ay, bx, by, cx, cy] :
                 {std::tuple{0.0f, -0.28f, -0.2f, -0.2f, -0.31f, -0.02f},
                  std::tuple{0.44f, 0.08f, 0.62f, 0.02f, 0.74f, 0.16f},
                  std::tuple{0.27f, 0.3f, 0.08f, 0.38f, -0.02f, 0.56f}}) {
              crack.startNewSubPath(at(ax, ay));
              crack.lineTo(at(bx, by));
              crack.lineTo(at(cx, cy));
            }
            const auto stroke = [&](float wide, juce::Colour colour) {
              g.setColour(colour);
              g.strokePath(crack, juce::PathStrokeType(wide, juce::PathStrokeType::mitered,
                                                       juce::PathStrokeType::rounded));
            };
            const float heat = 0.35f + 0.65f * hit;
            stroke(16.0f + 12.0f * hit, kHot.withAlpha(0.13f * heat));
            stroke(8.0f + 6.0f * hit, kHot.withAlpha(0.3f * heat));
            stroke(4.0f, juce::Colour(0xff160b22));
            stroke(1.6f + 2.2f * hit, kHot.brighter(hit).withAlpha(heat));

            // The ground, nearer ridges darker, which jumps too.
            for (const auto& [up, rough, shade] :
                 {std::tuple{0.25f, 0.05f, juce::Colour(0xff3a2f70)},
                  std::tuple{0.2f, 0.035f, juce::Colour(0xff1a1440)}}) {
              juce::Path ridge;
              ridge.startNewSubPath(window.getBottomLeft());
              for (float x = 0.0f; x <= width + 4.0f; x += 4.0f) {
                const float at = x / width * 9.0f + 60.0f * rough;
                const float high = up + rough * (std::sin(at) + 0.5f * std::sin(2.7f * at) +
                                                 0.22f * std::sin(7.9f * at));
                ridge.lineTo(window.getX() + x,
                             window.getBottom() - height * high * (0.8f + 0.03f * Kick(since)));
              }
              ridge.lineTo(window.getBottomRight());
              ridge.closeSubPath();
              g.setColour(shade);
              g.fillPath(ridge);
            }

            // What a seismograph makes of it, with now at the right.
            const float line = window.getBottom() - 0.085f * height;
            juce::Path trace;
            bool begun = false;
            for (float x = window.getX() + 0.3f * window.getWidth(); x <= window.getRight();
                 x += 1.5f) {
              const float ago = (window.getRight() - 24.0f - x) / 190.0f;
              const float then = now.seconds - ago;
              float level = 0.0f;
              if (ago >= 0.0f && then > 0.0f)
                level = Kick(std::fmod(then + kEvery - 0.8f, kEvery)) + Kick(now.poked - ago);
              const juce::Point<float> point(x, line - 0.07f * height * level);
              begun ? trace.lineTo(point) : trace.startNewSubPath(point);
              begun = true;
            }
            g.setColour(kHot.withAlpha(0.2f));
            g.strokePath(trace, juce::PathStrokeType(6.0f));
            g.setColour(kHot);
            g.strokePath(trace, juce::PathStrokeType(1.8f));
          }};
}

}  // namespace moonquake
