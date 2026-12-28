#include "domains/media/apps/fullmoon/scene.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

#include "domains/media/apps/fullmoon/parameters.h"
#include "domains/media/apps/fullmoon/synth.h"
#include "domains/media/libs/audio/ui/look.h"

namespace fullmoon {
namespace {

using audio::look::kGrid;

constexpr float kAcross = 16.0f * kGrid;  // Between a moon and what it modulates.
constexpr float kDown = 4.5f * kGrid;
constexpr float kLeast = 1.0f * kGrid;  // A moon's radius, silent and at full level.
constexpr float kMost = 2.25f * kGrid;

class Scene final : public juce::Component, private juce::Timer {
 public:
  Scene(juce::AudioProcessorValueTreeState& state, const Light& light, const audio::Moonlight& art)
      : reader_(state), light_(light), art_(art) {
    for (const auto& ids : id::kOperator)
      levels_.push_back(std::make_unique<juce::ParameterAttachment>(*state.getParameter(ids.level),
                                                                    [this](float) { repaint(); }));
    setComponentID("scene");
    setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
    startTimerHz(30);
  }

  bool hitTest(int x, int y) override { return Under({x, y}).has_value(); }

  void mouseDown(const juce::MouseEvent& event) override {
    held_ = Under(event.getMouseDownPosition());
    if (!held_) return;
    from_ = reader_.Read().operators[*held_].level + event.position.y / kTravel;
    levels_[*held_]->beginGesture();
  }
  void mouseDrag(const juce::MouseEvent& event) override {
    if (!held_) return;
    levels_[*held_]->setValueAsPartOfGesture(
        std::clamp(from_ - event.position.y / kTravel, 0.0f, 1.0f));
  }
  void mouseUp(const juce::MouseEvent&) override {
    if (held_) levels_[*held_]->endGesture();
    held_.reset();
  }

  void paint(juce::Graphics& g) override {
    const Patch patch = reader_.Read();
    g.setColour(art_.mist);
    g.fillPath(Wave(patch));
    if (patch.filter != FilterChoice::kOff) {
      g.setColour(audio::look::kMoonlight.planets[5]);
      g.strokePath(Response(patch), juce::PathStrokeType(2.0f));
    }
    const auto moons = Moons(patch);
    const Algorithm& algorithm = patch.wiring();
    for (size_t from = 0; from < kOperators; ++from)
      for (size_t to = 0; to < kOperators; ++to)
        if (algorithm.into[from][to]) DrawBeam(g, from, moons[from], moons[to]);
    for (size_t i = 0; i < kOperators; ++i)
      if (algorithm.heard[i]) DrawBeam(g, i, moons[i], moons[i].translated(0.6f * kAcross, 0.0f));
    if (patch.feedback > 0.0f) DrawFeedback(g, patch, moons.back());
    for (size_t i = 0; i < kOperators; ++i) DrawMoon(g, i, Radius(patch, i), moons[i]);
    audio::look::Place(g, art_.nebula.Glass(), getLocalBounds());
  }

 private:
  static constexpr float kTravel = 20.0f * kGrid;  // For all of an operator's level.

  static juce::Colour ColourOf(size_t i) { return audio::look::kMoonlight.planets[i]; }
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

  std::array<juce::Point<float>, kOperators> Moons(const Patch& patch) const {
    auto places = Chart(patch.wiring());
    float left = 0.0f;
    for (const auto& place : places) left = std::min(left, place.x);
    const auto middle = getLocalBounds().toFloat().getCentre();
    for (auto& place : places)
      place = middle + juce::Point<float>((place.x - left / 2.0f) * kAcross, place.y * kDown);
    return places;
  }

  std::optional<size_t> Under(juce::Point<int> at) const {
    const Patch patch = reader_.Read();
    const auto moons = Moons(patch);
    for (size_t i = 0; i < kOperators; ++i)
      if (moons[i].getDistanceFrom(at.toFloat()) <= std::max(Radius(patch, i), 1.5f * kGrid))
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

  void DrawFeedback(juce::Graphics& g, const Patch& patch, juce::Point<float> moon) const {
    const float radius = Radius(patch, kOperators - 1);
    g.setColour(ColourOf(kOperators - 1).withAlpha(std::lerp(0.3f, 1.0f, patch.feedback)));
    g.drawEllipse(juce::Rectangle<float>(1.8f * radius, 1.8f * radius)
                      .withCentre(moon.translated(-0.9f * radius, -0.6f * radius)),
                  std::lerp(1.0f, 3.0f, patch.feedback));
  }

  void DrawMoon(juce::Graphics& g, size_t i, float radius, juce::Point<float> centre) const {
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
    g.setColour(audio::look::kMoonlight.name);
    g.drawText(juce::String(i + 1), disc(kMost), juce::Justification::centred, false);
  }

  // What the filter does to middle C, from 20 Hz to 20 kHz.
  juce::Path Response(const Patch& patch) const {
    juce::Path path;
    for (int x = 0; x <= getWidth(); ++x) {
      const float along = static_cast<float>(x) / static_cast<float>(getWidth());
      const float gain =
          audio::Ladder::Magnitude(20.0f * std::pow(1000.0f, along), LadderOf(patch));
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
  const audio::Moonlight& art_;
  std::vector<std::unique_ptr<juce::ParameterAttachment>> levels_;
  std::optional<size_t> held_;
  float from_ = 0.0f;  // The level it would have at the top.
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

std::unique_ptr<juce::Component> CreateScene(juce::AudioProcessorValueTreeState& state,
                                             const Light& light, const audio::Moonlight& art) {
  return std::make_unique<Scene>(state, light, art);
}

}  // namespace fullmoon
