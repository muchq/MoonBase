#include "domains/media/apps/trucks/ramps.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "domains/media/apps/trucks/burst.h"
#include "domains/media/apps/trucks/synth.h"
#include "domains/media/libs/audio/plugin/parameters.h"
#include "domains/media/libs/audio/ui/look.h"

namespace trucks {
namespace {

using audio::look::kGrid;

constexpr float kLeast = 0.15f;  // How high a silent layer's ramp is.
constexpr int kTimes = 3 * kGrid;
constexpr float kSlop = 4.0f;     // Over a ramp, for the mouse.
constexpr float kWheels = 13.0f;  // Each way from the middle of the board.

// The floor's lengths.
constexpr std::array kLengths{0.03f, 0.06f, 0.1f, 0.2f, 0.3f,  0.5f,  0.8f, 1.2f,
                              2.0f,  3.0f,  5.0f, 8.0f, 12.0f, 20.0f, 35.0f};

float LengthFor(const Patch& patch) {
  const bool silent = !Heard(patch, kNoise) && !Heard(patch, kMetal) && !Heard(patch, kBoom);
  float needed = patch.by_envelope == Depths{} ? 0.0f : Length(patch.spare);
  for (size_t i = 0; i < kLayers; ++i)
    if (silent || Heard(patch, i)) needed = std::max(needed, Length(patch.contours[i]));
  const auto* const length = std::ranges::lower_bound(kLengths, needed / 0.9f);
  return length == kLengths.end() ? kLengths.back() : *length;
}

float Height(const Patch& patch, size_t layer) {
  return kLeast + (1.0f - kLeast) * patch.levels[layer];
}

}  // namespace

Ramps::Ramps(juce::AudioProcessorValueTreeState& state, const Played& played, const size_t& picked,
             const Paints& paints, audio::look::Backdrop& backdrop)
    : reader_(state),
      played_(played),
      picked_(picked),
      paints_(paints),
      backdrop_(backdrop),
      seen_(reader_.Read()) {
  setComponentID("ramps");
  setMouseCursor(juce::MouseCursor::PointingHandCursor);
  startTimerHz(30);
}

void Ramps::timerCallback() {
  const Patch patch = reader_.Read();
  const float played = played_;
  if (patch != seen_ || played != seen_played_) repaint();
  seen_ = patch;
  seen_played_ = played;
}

float Ramps::seconds() const { return LengthFor(reader_.Read()); }

juce::Rectangle<float> Ramps::Park() const {
  return getLocalBounds()
      .withTrimmedBottom(kTimes)
      .withTrimmedTop(3 * kGrid)
      .reduced(3 * kGrid, 0)
      .toFloat();
}

float Ramps::Across(float at, float seconds) const {
  return Park().getX() + Park().getWidth() * std::sqrt(std::clamp(at / seconds, 0.0f, 1.0f));
}

juce::Point<float> Ramps::Top(size_t layer, float at) const {
  const Patch patch = reader_.Read();
  return {Across(at, LengthFor(patch)),
          Park().getBottom() -
              Park().getHeight() * Height(patch, layer) * LevelAt(patch.contours[layer], at)};
}

std::array<std::optional<float>, kLayers> Ramps::Under(juce::Point<int> at) const {
  const auto park = Park();
  const auto point = at.toFloat();
  std::array<std::optional<float>, kLayers> under;
  if (point.x < park.getX() || point.x > park.getRight() || point.y > park.getBottom())
    return under;
  const Patch patch = reader_.Read();
  const float along = (point.x - park.getX()) / park.getWidth();
  const float time = along * along * LengthFor(patch);
  for (size_t i = 0; i < kLayers; ++i) {
    const float up = Height(patch, i) * LevelAt(patch.contours[i], time);
    const float away = point.y - (park.getBottom() - park.getHeight() * up);
    if (up > 0.0f && away >= -kSlop) under[i] = away;
  }
  return under;
}

std::optional<size_t> Ramps::LayerAt(juce::Point<int> at) const {
  const auto under = Under(at);
  std::optional<size_t> nearest;
  for (size_t i = 0; i < kLayers; ++i)
    if (under[i] && (!nearest || *under[i] < *under[*nearest])) nearest = i;
  return nearest;
}

std::optional<size_t> Ramps::NextAt(juce::Point<int> at) const {
  const auto over = LayerAt(at);
  if (!over) return std::nullopt;
  const auto under = Under(at);
  for (size_t i = 1; i <= kLayers; ++i) {
    const size_t next = (picked_ + i) % kLayers;
    if (under[next] && *under[next] - *under[*over] < 1.0f) return next;
  }
  return over;
}

void Ramps::mouseMove(const juce::MouseEvent& event) {
  const auto next = NextAt(event.getPosition());
  on_hint(next ? juce::String(kLayerNames[*next]) +
                     juce::String(juce::CharPointer_UTF8(" \u00b7 click to shape it"))
               : juce::String());
}

void Ramps::mouseDown(const juce::MouseEvent& event) {
  if (const auto next = NextAt(event.getPosition())) on_pick(*next);
  mouseMove(event);  // Another may be next now.
}

juce::Path Ramps::Shape(const Contour& contour, float height, float seconds) const {
  const auto park = Park();
  juce::Path path;
  path.startNewSubPath(park.getBottomLeft());
  const float end = Across(Length(contour), seconds);
  for (float x = park.getX(); x <= end; x += 1.0f) {
    const float along = (x - park.getX()) / park.getWidth();
    const float level = LevelAt(contour, along * along * seconds);
    path.lineTo(x, park.getBottom() - park.getHeight() * height * level);
  }
  path.lineTo(end, park.getBottom());
  return path;
}

void Ramps::paint(juce::Graphics& g) {
  const Patch patch = reader_.Read();
  const float length = LengthFor(patch);
  const auto park = Park();
  DrawTimes(g, length);
  // The picked one over the rest.
  std::array<size_t, kLayers> order{kNoise, kMetal, kBoom};
  std::ranges::stable_partition(order, [&](size_t i) { return i != picked_; });
  for (size_t i : order) {
    const auto ramp = Shape(patch.contours[i], Height(patch, i), length);
    const auto colour = paints_.layers[i];
    const bool picked = i == picked_;
    if (Heard(patch, i)) {
      const float solid = picked ? 0.85f : 0.55f;
      g.setGradientFill({colour.withAlpha(solid), park.getTopLeft(),
                         colour.darker(0.8f).withAlpha(solid), park.getBottomLeft(), false});
      g.fillPath(ramp);
    }
    g.setColour(colour.brighter(0.3f).withAlpha(picked ? 1.0f : 0.6f));
    g.strokePath(ramp, juce::PathStrokeType(picked ? 2.5f : 1.5f));
  }
  juce::Path dashes;
  constexpr std::array kDashes{6.0f, 4.0f};
  juce::PathStrokeType(2.0f).createDashedStroke(dashes, Shape(patch.spare, 1.0f, length),
                                                kDashes.data(), static_cast<int>(kDashes.size()));
  g.setColour(paints_.envelope.withAlpha(patch.by_envelope == Depths{} ? 0.35f : 1.0f));
  g.fillPath(dashes);
  g.setColour(paints_.line);
  g.fillRect(0.0f, park.getBottom(), static_cast<float>(getWidth()), 2.0f);
  DrawBoard(g, patch, length);
  audio::look::Place(g, backdrop_.Glass(), getLocalBounds());
}

void Ramps::DrawTimes(juce::Graphics& g, float seconds) const {
  const auto park = Park();
  g.setFont(audio::look::Type());
  float labelled = park.getRight() + 2.0f * kGrid;  // As far left as there is a time.
  // From the end, by tens and ones of seconds and so on down.
  for (int decade = 10000; decade > 0; decade /= 10) {
    for (int count : {5, 2, 1}) {
      const float at = static_cast<float>(count * decade) / 1000.0f;
      if (at > seconds) continue;
      const float x = Across(at, seconds);
      constexpr float kWidth = 7.0f * kGrid;
      if (x + kWidth / 2.0f > labelled) continue;
      labelled = x - kWidth / 2.0f;
      g.setColour(paints_.line.withAlpha(0.15f));
      g.fillRect(x - 0.5f, park.getY(), 1.0f, park.getHeight());
      g.setColour(paints_.line);
      g.drawText(audio::kSeconds.format(at, 0),
                 juce::Rectangle<float>(kWidth, 2.0f * kGrid)
                     .withCentre({x, static_cast<float>(getHeight()) - kTimes / 2.0f + 1.0f}),
                 juce::Justification::centred, false);
    }
  }
}

void Ramps::DrawBoard(juce::Graphics& g, const Patch& patch, float seconds) const {
  const auto park = Park();
  const float played = played_;
  const bool riding = played >= 0.0f && played <= seconds;
  const float middle = std::clamp(riding ? Across(played, seconds) : park.getRight(),
                                  park.getX() + kWheels, park.getRight() - kWheels);
  const auto wheel = [&](float x) {
    const float along = (x - park.getX()) / park.getWidth();
    const float level = LevelAt(patch.contours[picked_], along * along * seconds);
    return juce::Point<float>(x,
                              park.getBottom() - park.getHeight() * Height(patch, picked_) * level);
  };
  const auto back = wheel(middle - kWheels), front = wheel(middle + kWheels);
  const float turn = std::atan2(front.y - back.y, front.x - back.x);
  constexpr float kRadius = 4.0f;
  // Flat, with its wheels on a floor at 0, and then put where it is.
  juce::Path deck;
  deck.startNewSubPath(-27.0f, -16.0f);
  deck.quadraticTo(-22.0f, -11.0f, -16.0f, -11.0f);
  deck.lineTo(16.0f, -11.0f);
  deck.quadraticTo(22.0f, -11.0f, 27.0f, -16.0f);
  const juce::Graphics::ScopedSaveState saved(g);
  g.addTransform(juce::AffineTransform::rotation(turn).translated((back + front) / 2.0f));
  g.setColour(paints_.line);
  g.strokePath(deck, juce::PathStrokeType(3.5f, juce::PathStrokeType::curved,
                                          juce::PathStrokeType::rounded));
  for (float x : {-kWheels, kWheels}) {
    g.setColour(paints_.line);
    g.drawLine(x, -10.0f, x, -kRadius, 3.0f);  // The truck.
    const auto wheel_at =
        juce::Rectangle<float>(2.0f * kRadius, 2.0f * kRadius).withCentre({x, -kRadius});
    g.setColour(paints_.layers[picked_]);
    g.fillEllipse(wheel_at);
    g.setColour(paints_.line);
    g.drawEllipse(wheel_at, 1.5f);
  }
}

}  // namespace trucks
