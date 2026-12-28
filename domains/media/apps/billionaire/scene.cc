#include "domains/media/apps/billionaire/scene.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/media/apps/billionaire/parameters.h"
#include "domains/media/apps/billionaire/synth.h"
#include "domains/media/libs/audio/ui/look.h"

namespace billionaire {
namespace {

using audio::look::kGrid;

constexpr float kLeast = 1.25f * kGrid;  // A ball's radius, silent and at full level.
constexpr float kMost = 3.0f * kGrid;

// How far the mouse goes before a click is a drag.
constexpr float kSlip = 3.0f;

bool Moves(const Depths& depths, size_t i) {
  for (const auto& of : {kRatioDepths, kFineDepths, kLevelDepths})
    if (depths.*of[i] != 0.0f) return true;
  return i == kOperators - 1 && depths.feedback != 0.0f;
}

class Balls final : public Scene, private juce::Timer {
 public:
  Balls(juce::AudioProcessorValueTreeState& state, const Light& light, const size_t& picked,
        const Art& art, SceneEvents events)
      : reader_(state), light_(light), picked_(picked), art_(art), events_(std::move(events)) {
    for (const auto& ids : id::kOperator)
      levels_.push_back(std::make_unique<juce::ParameterAttachment>(*state.getParameter(ids.level),
                                                                    [this](float) { repaint(); }));
    setComponentID("scene");
    setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
    startTimerHz(30);
  }

  bool hitTest(int x, int y) override { return Under({x, y}).has_value(); }

  std::optional<size_t> OperatorAt(juce::Point<int> at) const override { return Under(at); }

  void mouseMove(const juce::MouseEvent& event) override {
    if (const auto over = Under(event.getPosition()))
      events_.on_hint(juce::String(
          juce::CharPointer_UTF8(("Operator " + std::to_string(*over + 1) +
                                  " \u00b7 click to edit it \u00b7 drag \u2195 for its level")
                                     .c_str())));
  }
  void mouseExit(const juce::MouseEvent&) override { events_.on_hint({}); }

  void mouseDown(const juce::MouseEvent& event) override {
    held_ = Under(event.getMouseDownPosition());
    if (!held_) return;
    events_.on_pick(*held_);
    down_ = event.position;
    dragging_ = false;
  }
  void mouseDrag(const juce::MouseEvent& event) override {
    if (!held_) return;
    if (!dragging_) {
      if (event.position.getDistanceFrom(down_) < kSlip) return;
      dragging_ = true;
      from_ = reader_.Read().operators[*held_].level + down_.y / kTravel;
      levels_[*held_]->beginGesture();
    }
    levels_[*held_]->setValueAsPartOfGesture(
        std::clamp(from_ - event.position.y / kTravel, 0.0f, 1.0f));
  }
  void mouseUp(const juce::MouseEvent&) override {
    if (held_ && dragging_) levels_[*held_]->endGesture();
    held_.reset();
  }

  void paint(juce::Graphics& g) override {
    const Patch patch = reader_.Read();
    g.setColour(art_.wave);
    if (patch != drawn_ || size_ != getLocalBounds()) {
      // An envelope moves far more often than these do.
      wave_ = Wave(patch);
      response_ = patch.filter == FilterChoice::kOff ? juce::Path() : Response(patch);
      drawn_ = patch;
      size_ = getLocalBounds();
    }
    g.fillPath(wave_);
    g.setColour(audio::look::kRust.caps[5]);
    g.strokePath(response_, juce::PathStrokeType(2.0f));
    const auto balls = Middles(patch);
    const Algorithm& algorithm = patch.wiring();
    for (size_t from = 0; from < kOperators; ++from)
      for (size_t to = 0; to < kOperators; ++to)
        if (algorithm.into[from][to]) DrawBeam(g, from, balls[from], balls[to]);
    for (size_t i = 0; i < kOperators; ++i)
      if (algorithm.heard[i]) DrawBeam(g, i, balls[i], balls[i].translated(0.6f * kApart.x, 0.0f));
    if (patch.feedback > 0.0f) DrawFeedback(g, patch, balls.back());
    for (size_t i = 0; i < kOperators; ++i) {
      DrawBall(g, i, Radius(patch, i), balls[i]);
      if (Moves(patch.lfo_1, i)) DrawDot(g, balls[i], Radius(patch, i), -1.0f, art_.lfo);
      if (Moves(patch.lfo_2, i)) DrawDot(g, balls[i], Radius(patch, i), 1.0f, art_.second_lfo);
    }
    audio::look::Place(g, art_.panel.Glass(), getLocalBounds());
  }

 private:
  static constexpr float kTravel = 20.0f * kGrid;  // For all of an operator's level.

  static juce::Colour ColourOf(size_t i) { return audio::look::kRust.caps[i]; }
  static float Radius(const Patch& patch, size_t i) {
    return std::lerp(kLeast, kMost, patch.operators[i].level);
  }

  void timerCallback() override {
    const Patch patch = reader_.Read();
    std::array<float, kOperators> light;
    for (size_t i = 0; i < kOperators; ++i) light[i] = light_[i].load();
    if (patch != seen_ || light != seen_light_) repaint();
    seen_ = patch;
    seen_light_ = light;
  }

  std::array<juce::Point<float>, kOperators> Middles(const Patch& patch) const {
    return Places(patch.wiring(), getLocalBounds().toFloat());
  }

  std::optional<size_t> Under(juce::Point<int> at) const {
    const Patch patch = reader_.Read();
    const auto balls = Middles(patch);
    for (size_t i = 0; i < kOperators; ++i)
      if (balls[i].getDistanceFrom(at.toFloat()) <= std::max(Radius(patch, i), 1.5f * kGrid))
        return i;
    return std::nullopt;
  }

  void DrawBeam(juce::Graphics& g, size_t from, juce::Point<float> start,
                juce::Point<float> end) const {
    const float bright = 0.35f + 0.65f * light_[from].load();
    g.setGradientFill({ColourOf(from).withAlpha(bright), start,
                       ColourOf(from).withAlpha(0.25f * bright), end, false});
    g.drawLine({start, end}, 3.0f);
  }

  void DrawFeedback(juce::Graphics& g, const Patch& patch, juce::Point<float> ball) const {
    const float radius = Radius(patch, kOperators - 1);
    g.setColour(ColourOf(kOperators - 1).withAlpha(std::lerp(0.3f, 1.0f, patch.feedback)));
    g.drawEllipse(juce::Rectangle<float>(1.8f * radius, 1.8f * radius)
                      .withCentre(ball.translated(-0.9f * radius, -0.6f * radius)),
                  std::lerp(1.0f, 3.0f, patch.feedback));
  }

  void DrawBall(juce::Graphics& g, size_t i, float radius, juce::Point<float> centre) const {
    const auto colour = ColourOf(i);
    const float light = light_[i].load();
    const auto disc = [&](float size) {
      return juce::Rectangle<float>(2.0f * size, 2.0f * size).withCentre(centre);
    };
    const float halo = radius * (1.5f + 0.8f * light);
    g.setGradientFill({colour.withAlpha(0.35f + 0.6f * light), centre, colour.withAlpha(0.0f),
                       centre.translated(halo, 0.0f), true});
    g.fillEllipse(disc(halo));
    // Lit from the upper left, as everything is.
    const auto lit = centre + juce::Point<float>(-0.45f, -0.5f) * radius;
    juce::ColourGradient shade(colour.brighter(0.9f), lit, colour.darker(0.5f),
                               lit.translated(1.8f * radius, 0.0f), true);
    shade.addColour(0.45, colour);
    g.setGradientFill(shade);
    g.fillEllipse(disc(radius));
    g.setFont(audio::look::Type());
    if (i == picked_) {
      g.setColour(audio::look::kRust.ink);
      g.drawEllipse(disc(radius + 3.0f), 2.5f);
    }
    g.setColour(audio::look::kRust.name);
    g.drawText(juce::String(i + 1), disc(kMost), juce::Justification::centred, false);
  }

  // At the right of a ball, above or below its middle.
  static void DrawDot(juce::Graphics& g, juce::Point<float> ball, float radius, float side,
                      juce::Colour colour) {
    const auto at = ball + juce::Point<float>(0.75f, 0.75f * side) * (radius + 6.0f);
    const auto dot = juce::Rectangle<float>(9.0f, 9.0f).withCentre(at);
    g.setColour(audio::look::kRust.edge);
    g.fillEllipse(dot.expanded(1.5f));
    g.setColour(colour);
    g.fillEllipse(dot);
  }

  // What the filter does to middle C, from 20 Hz to 20 kHz.
  juce::Path Response(const Patch& patch) const {
    juce::Path path;
    for (int x = 0; x <= getWidth(); ++x) {
      const float along = static_cast<float>(x) / static_cast<float>(getWidth());
      const float gain = Passed(patch, 20.0f * std::pow(1000.0f, along));
      const float db = 20.0f * std::log10(std::max(gain, 1e-6f));
      const float y = static_cast<float>(getHeight()) * (0.4f - db / 75.0f);
      const juce::Point<float> point(static_cast<float>(x), y);
      x == 0 ? path.startNewSubPath(point) : path.lineTo(point);
    }
    return path;
  }

  juce::Path Wave(const Patch& patch) const {
    const auto width = static_cast<float>(getWidth());
    const auto ground = static_cast<float>(getHeight());
    std::vector<float> wave;
    float peak = 0.25f;  // A quiet sound stays small.
    for (float x = 0.0f; x <= width; x += 1.0f) {
      wave.push_back(Shape(patch, 2.0f * x / width));
      peak = std::max(peak, std::abs(wave.back()));
    }
    juce::Path path;
    path.startNewSubPath(0.0f, ground);
    for (size_t i = 0; i < wave.size(); ++i)
      path.lineTo(static_cast<float>(i), ground * (0.5f - 0.38f * wave[i] / peak));
    path.lineTo(width, ground);
    path.closeSubPath();
    return path;
  }

  const PatchReader reader_;
  const Light& light_;
  const size_t& picked_;
  const Art& art_;
  const SceneEvents events_;
  std::vector<std::unique_ptr<juce::ParameterAttachment>> levels_;
  std::optional<size_t> held_;
  juce::Point<float> down_;  // Where the mouse went down.
  bool dragging_ = false;
  float from_ = 0.0f;  // The level it would have at the top.
  // The curves for `drawn_` in a window of `size_`.
  juce::Path wave_, response_;
  Patch drawn_;
  juce::Rectangle<int> size_;
  // What the timer last saw.
  Patch seen_ = reader_.Read();
  std::array<float, kOperators> seen_light_{};
};

}  // namespace

std::array<juce::Point<float>, kOperators> Chart(const Algorithm& algorithm) {
  std::array<juce::Point<float>, kOperators> places;
  // What an operator modulates comes before it, so that has a place already.
  for (size_t i = 0; i < kOperators; ++i) {
    float left = 1.0f, y = 0.0f, onto = 0.0f;
    for (size_t to = 0; to < i; ++to) {
      if (!algorithm.into[i][to]) continue;
      left = std::min(left, places[to].x);
      y += places[to].y;
      ++onto;
    }
    // Side by side with those that modulate the same.
    float before = 0.0f, after = 0.0f;
    for (size_t other = 0; other < kOperators; ++other)
      if (other != i && algorithm.into[other] == algorithm.into[i]) ++(other < i ? before : after);
    places[i] = {left - 1.0f, y / std::max(onto, 1.0f) + (before - after) / 2.0f};
  }
  return places;
}

std::array<juce::Point<float>, kOperators> Places(const Algorithm& algorithm,
                                                  juce::Rectangle<float> area,
                                                  juce::Point<float> apart) {
  auto places = Chart(algorithm);
  float left = 0.0f;
  for (const auto& place : places) left = std::min(left, place.x);
  for (auto& place : places)
    place =
        area.getCentre() + juce::Point<float>((place.x - left / 2.0f) * apart.x, place.y * apart.y);
  return places;
}

std::unique_ptr<Scene> CreateScene(juce::AudioProcessorValueTreeState& state, const Light& light,
                                   const size_t& picked, const Art& art, SceneEvents events) {
  return std::make_unique<Balls>(state, light, picked, art, std::move(events));
}

}  // namespace billionaire
