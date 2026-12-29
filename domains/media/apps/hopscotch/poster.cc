#include "domains/media/apps/hopscotch/poster.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

#include "domains/media/apps/hopscotch/chalk.h"
#include "domains/media/libs/audio/ui/look.h"

namespace hopscotch {
namespace {

constexpr float kHop = 0.55f;  // Seconds.

// The court, from the bottom up, in squares from the middle of its foot.
constexpr std::array<juce::Point<float>, 8> kCourt{{{0.0f, 0.5f},
                                                    {0.0f, 1.5f},
                                                    {-0.5f, 2.5f},
                                                    {0.5f, 2.5f},
                                                    {0.0f, 3.5f},
                                                    {-0.5f, 4.5f},
                                                    {0.5f, 4.5f},
                                                    {0.0f, 5.5f}}};

struct Court {
  // Outlines, as a poster can't use a font while it is drawn. Each is 1 high, about 0.
  Court() {
    for (size_t i = 0; i < numbers.size(); ++i) {
      juce::GlyphArrangement glyphs;
      glyphs.addLineOfText(audio::look::Type().withPointHeight(40.0f),
                           juce::String(static_cast<int>(i) + 1), 0.0f, 0.0f);
      glyphs.createPath(numbers[i]);
      const auto bounds = numbers[i].getBounds();
      numbers[i].applyTransform(
          juce::AffineTransform::translation(-bounds.getCentreX(), -bounds.getCentreY())
              .scaled(1.0f / bounds.getHeight()));
    }
  }

  const juce::SharedResourcePointer<Box> box;
  std::array<juce::Path, kCourt.size()> numbers;
};

}  // namespace

audio::Poster AboutPoster() {
  return {"Say that again. Say that again.",
          [court = juce::SharedResourcePointer<Court>()](
              juce::Graphics& g, juce::Rectangle<float> window, const audio::Moment& now) {
            const auto stage = audio::Stage(window);
            const float size = 0.17f * stage.getHeight();
            const juce::Graphics::ScopedSaveState state(g);
            const float sway = 0.012f * std::sin(0.6f * now.seconds);
            g.addTransform(juce::AffineTransform::rotation(0.2f + sway + 0.02f * now.lean.x)
                               .translated(stage.getCentre() - now.lean * 10.0f));
            const auto place = [&](size_t i) {
              const auto& at = kCourt[i % kCourt.size()];
              return juce::Point<float>(at.x, 3.0f - at.y) * size;
            };

            const float hops = now.seconds / kHop;
            const auto last = static_cast<size_t>(hops);
            const float along = hops - std::floor(hops);
            const float drawn = 8.0f * audio::Arrive(now.seconds, 1.2f);
            for (size_t i = 0; i < kCourt.size(); ++i) {
              const float there = std::clamp(drawn - static_cast<float>(i), 0.0f, 1.0f);
              const auto area = juce::Rectangle<float>(size, size).withCentre(place(i));
              juce::Path square;
              square.addRoundedRectangle(area.reduced(0.035f * size), 0.06f * size);
              // Lit as it is landed on, and then for less and less.
              const float since = std::fmod(hops - static_cast<float>(i) + 8.0f * 1000.0f, 8.0f);
              const float lit = hops < static_cast<float>(i) ? 0.0f : std::exp(-0.55f * since);
              g.setFillType(court->box->Stick(i, there * (0.12f + 0.88f * lit)));
              g.fillPath(square);
              g.setFillType(court->box->White(there));
              g.strokePath(square, juce::PathStrokeType(0.045f * size));
              const auto number = juce::AffineTransform::scale(0.42f * size).translated(place(i));
              if (lit > 0.5f) g.setColour(juce::Colour(0xff1b2123).withAlpha(there));
              g.fillPath(court->numbers[i], number);
            }

            const float rise = 4.0f * along * (1.0f - along);
            const auto from = place(last), to = place(last + 1);
            // From the last square it is thrown back to the first.
            const float high = last % kCourt.size() == kCourt.size() - 1 ? 1.2f : 0.6f;
            const auto ground = from + (to - from) * along;
            for (int echo = 0; echo < 4; ++echo) {
              const float t = now.poked - 0.28f * static_cast<float>(echo);
              if (t < 0.0f || t > 1.1f) continue;
              const float strength = std::pow(0.6f, static_cast<float>(echo)) * (1.0f - t / 1.1f);
              const float radius = size * (0.4f + 2.6f * audio::Arrive(t, 1.1f));
              juce::Path ring;
              ring.addCentredArc(ground.x, ground.y, radius, radius, 0.0f, 0.0f,
                                 juce::MathConstants<float>::twoPi, true);
              g.setFillType(court->box->Stick(static_cast<size_t>(now.pokes), strength));
              g.strokePath(ring, juce::PathStrokeType(0.07f * size));
            }
            const float shade = 0.34f * size * (1.0f - 0.35f * rise);
            g.setColour(juce::Colours::black.withAlpha(0.4f));
            g.fillEllipse(juce::Rectangle<float>(shade, 0.8f * shade).withCentre(ground));
            DrawStone(g, ground.translated(0.0f, -high * size * rise), size * (0.36f + 0.1f * rise),
                      kSticks[0]);
          }};
}

}  // namespace hopscotch
