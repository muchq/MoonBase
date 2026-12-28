#include "domains/media/apps/billionaire/poster.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <memory>
#include <vector>

#include "domains/media/libs/audio/ui/look.h"

namespace billionaire {
namespace {

constexpr float kTwoPi = juce::MathConstants<float>::twoPi;

// Whole, so that the figure closes.
struct Ratios {
  float across, down, first, second;
};
constexpr std::array kFigures{Ratios{3, 2, 5, 1}, Ratios{1, 2, 7, 3}, Ratios{4, 3, 1, 8},
                              Ratios{2, 5, 3, 3}, Ratios{1, 1, 6, 4}};

// Two operators, each moved by another: -1..1 or so each way.
juce::Point<float> Trace(const Ratios& ratios, float along, float seconds, float depth) {
  const float turn = kTwoPi * along;
  const float x = std::sin(ratios.across * turn + 0.21f * seconds +
                           depth * std::sin(ratios.first * turn + 0.5f * seconds));
  const float y = std::cos(ratios.down * turn +
                           0.8f * depth * std::sin(ratios.second * turn - 0.37f * seconds));
  return {x, y};
}

}  // namespace

audio::Poster AboutPoster() {
  const auto halo = std::make_shared<audio::Halo>();
  return {"Four operators. Questionable ethics.",
          [halo](juce::Graphics& g, juce::Rectangle<float> window, const audio::Moment& now) {
            const auto stage = audio::Stage(window);
            const auto size = static_cast<int>(kFigures.size());
            const auto& to = kFigures[static_cast<size_t>(now.pokes % size)];
            const auto& from = kFigures[static_cast<size_t>((now.pokes + size - 1) % size)];
            const float turned = audio::Arrive(now.poked, 0.9f);
            const float depth =
                0.55f + 0.45f * std::sin(0.31f * now.seconds) + 1.6f * std::exp(-now.poked / 0.35f);
            const float reach = 0.46f * stage.getWidth() * audio::Arrive(now.seconds, 1.0f);
            const auto place = [&](float along) {
              const auto a = Trace(from, along, now.seconds, depth);
              const auto b = Trace(to, along, now.seconds, depth);
              return stage.getCentre() + (a + (b - a) * turned) * reach - now.lean * 8.0f;
            };
            const auto figure = [&](int steps) {
              juce::Path path;
              path.startNewSubPath(place(0.0f));
              for (int i = 1; i < steps; ++i)
                path.lineTo(place(static_cast<float>(i) / static_cast<float>(steps)));
              path.closeSubPath();
              return path;
            };
            const auto beam = figure(1000), glow = figure(350);
            const auto amber = audio::look::kRust.blue;
            halo->Draw(g, stage.getCentre(), 0.8f * stage.getWidth(), amber.withAlpha(0.16f));
            // A phosphor glows round the beam.
            for (const auto& [wide, bright] : {std::pair{12.0f, 0.07f}, {6.0f, 0.16f}}) {
              g.setColour(amber.withAlpha(bright));
              g.strokePath(glow, juce::PathStrokeType(wide));
            }
            g.setColour(amber.withAlpha(0.35f));
            g.strokePath(beam, juce::PathStrokeType(3.2f));
            g.setColour(amber.brighter(0.6f));
            g.strokePath(beam, juce::PathStrokeType(1.5f));
            // The four, running round it.
            for (size_t i = 0; i < 4; ++i) {
              const float along =
                  std::fmod(0.045f * now.seconds + 0.25f * static_cast<float>(i), 1.0f);
              const auto at = place(along);
              const auto colour = audio::look::kRust.caps[i];
              audio::DrawHalo(g, at, 26.0f, colour.withAlpha(0.8f));
              g.setGradientFill({colour.brighter(1.2f), at.translated(-3.0f, -3.0f), colour,
                                 at.translated(6.0f, 6.0f), true});
              g.fillEllipse(juce::Rectangle(17.0f, 17.0f).withCentre(at));
            }
          }};
}

}  // namespace billionaire
