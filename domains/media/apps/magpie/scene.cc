#include "domains/media/apps/magpie/scene.h"

#include <algorithm>
#include <cmath>

#include "domains/media/apps/magpie/bird.h"
#include "domains/media/apps/magpie/patch.h"
#include "domains/media/libs/audio/ui/look.h"

namespace magpie {
namespace {

using audio::look::kGrid;

constexpr float kSide = 3.0f * kGrid;   // Clear at either end.
constexpr float kBird = 5.0f * kGrid;   // High.
constexpr float kWords = 3.0f * kGrid;  // Underneath.
constexpr float kReach = 1.0f * kGrid;  // Of a marker, to take it by.

}  // namespace

Scene::Scene(juce::AudioProcessorValueTreeState& state, const Deck& deck,
             audio::look::Backdrop& backdrop, juce::Colour wave)
    : deck_(deck),
      backdrop_(backdrop),
      wave_(wave),
      // Neither goes past the other.
      start_(AddHandle(
          *state.getParameter(id::kStart),
          [this](float start, float right) {
            return std::min(start + right / Field().getWidth(), end_.Value());
          },
          Way::kAcross)),
      end_(AddHandle(
          *state.getParameter(id::kEnd),
          [this](float start, float right) {
            return std::max(start + right / Field().getWidth(), start_.Value());
          },
          Way::kAcross)),
      loop_start_(AddHandle(
          *state.getParameter(id::kLoopStart),
          [this](float start, float right) {
            return std::min(start + right / Field().getWidth(), end_.Value());
          },
          Way::kAcross)),
      looping_(*state.getParameter(id::kLoop),
               [this](float loop) {
                 loop_ = loop;
                 repaint();
               }),
      loaded_(deck.loaded()) {
  setComponentID("scene");
  setTitle("The recording, and a magpie that walks along it as it plays");
  looping_.sendInitialUpdate();
  startTimerHz(kFramesPerSecond);
}

void Scene::timerCallback() {
  if (auto loaded = deck_.loaded(); loaded.recording != loaded_.recording) {
    loaded_ = std::move(loaded);
    problem_ = {};
    Measure();
    repaint();
  }
  const float place = deck_.place.load(std::memory_order_relaxed);
  if (place == place_) return;
  place_ = place;
  repaint();
}

void Scene::Say(const juce::String& problem) {
  problem_ = problem;
  repaint();
}

void Scene::Offer(bool held) {
  offered_ = held;
  repaint();
}

juce::String Scene::Title() const {
  if (offered_) return "Let go to play it";
  if (problem_.isNotEmpty()) return problem_;
  if (loaded_.problem.isNotEmpty()) return loaded_.name + ": " + loaded_.problem;
  const auto name = loaded_.name.isEmpty() ? juce::String("Something shiny") : loaded_.name;
  const float seconds = static_cast<float>(loaded_.recording->size()) / loaded_.recording->rate();
  return name + juce::String(juce::CharPointer_UTF8(" \u00b7 ")) + juce::String(seconds, 2) + " s";
}

juce::Rectangle<float> Scene::Field() const {
  return getLocalBounds()
      .toFloat()
      .withTrimmedBottom(kWords)
      .withTrimmedTop(kBird + kGrid)
      .reduced(kSide, 0.0f);
}

float Scene::Across(float place) const {
  const auto field = Field();
  return field.getX() + std::clamp(place, 0.0f, 1.0f) * field.getWidth();
}

juce::Point<float> Scene::Feet() const {
  const auto field = Field();
  const float x = Across(place_ < 0.0f ? start_.Value() : place_);
  const auto at = static_cast<size_t>(std::max(x - field.getX(), 0.0f));
  // On the highest thing under it.
  float reach = 0.02f;
  for (size_t i = at < 6 ? 0 : at - 6; i < std::min(at + 7, reach_.size()); ++i)
    reach = std::max(reach, reach_[i]);
  return {x, field.getCentreY() - reach * field.getHeight() / 2.0f};
}

void Scene::Measure() {
  const auto& samples = loaded_.recording->samples();
  reach_.assign(static_cast<size_t>(std::max(Field().getWidth(), 0.0f)), 0.0f);
  const size_t size = samples.left.size();
  for (size_t i = 0; i < reach_.size(); ++i) {
    const size_t from = i * size / reach_.size();
    const size_t to = std::min(std::max((i + 1) * size / reach_.size(), from + 1), size);
    for (const auto* side : {&samples.left, &samples.right})
      for (size_t at = from; at < to && !side->empty(); ++at)
        reach_[i] = std::max(reach_[i], std::abs((*side)[at]));
  }
  // As tall as it can be, so that a quiet one can be seen too.
  const float most = reach_.empty() ? 0.0f : *std::ranges::max_element(reach_);
  if (most > 0.0f)
    for (float& reach : reach_) reach /= most;
}

void Scene::resized() { Measure(); }

audio::Draggable::Handle* Scene::Under(juce::Point<float> at) {
  const auto field = Field();
  if (at.y < field.getY() || at.y > field.getBottom()) return nullptr;
  const auto away = [&](const Handle& marker) { return std::abs(Across(marker.Value()) - at.x); };
  if (looped() && at.y > field.getCentreY() && away(loop_start_) <= kReach) return &loop_start_;
  Handle* const nearest = away(start_) < away(end_)   ? &start_
                          : away(end_) < away(start_) ? &end_
                          // Together, whichever has somewhere to go.
                          : start_.Value() > 0.5f ? &start_
                                                  : &end_;
  return away(*nearest) <= kReach ? nearest : nullptr;
}

void Scene::paint(juce::Graphics& g) {
  const auto& theme = backdrop_.theme();
  g.setColour(theme.menu.withAlpha(0.6f));  // Or the sky outshines the wave.
  g.fillRect(getLocalBounds());
  DrawWave(g);
  DrawMarker(g, start_, theme.blue, true);
  DrawMarker(g, end_, theme.blue, true);
  if (looped()) DrawMarker(g, loop_start_, theme.ink, false);
  DrawBird(g, Feet(), kBird, theme.name);

  auto words = getLocalBounds().toFloat().removeFromBottom(kWords).reduced(kSide, 0.0f);
  g.setFont(audio::look::Type());
  g.setColour(theme.ink);
  g.drawText(Title(), words, juce::Justification::centredLeft, true);
  audio::look::Place(g, backdrop_.Glass(), getLocalBounds());
  if (!offered_) return;
  g.setColour(theme.blue);
  g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(3.0f), 6.0f, 2.0f);
}

void Scene::DrawWave(juce::Graphics& g) const {
  const auto field = Field();
  const float start = Across(start_.Value()), end = Across(end_.Value());
  const float back = Across(loop_start_.Value());
  if (looped() && back < end) {
    g.setColour(wave_.withAlpha(0.18f));
    g.fillRect(
        juce::Rectangle<float>::leftTopRightBottom(back, field.getY(), end, field.getBottom()));
  }
  // What a loop goes back to is played too.
  const float from = looped() ? std::min(start, back) : start;
  for (size_t i = 0; i < reach_.size(); i += 2) {
    const float x = field.getX() + static_cast<float>(i);
    const bool plays = x + 1.0f >= from && x <= end;
    g.setColour(wave_.withAlpha(plays ? 0.95f : 0.3f));
    const float high = std::max(reach_[i], i + 1 < reach_.size() ? reach_[i + 1] : 0.0f);
    g.fillRect(juce::Rectangle<float>(1.5f, std::max(high * field.getHeight(), 1.5f))
                   .withCentre({x, field.getCentreY()}));
  }
}

void Scene::DrawMarker(juce::Graphics& g, const Handle& marker, juce::Colour colour,
                       bool upper) const {
  const auto field = Field();
  const float x = Across(marker.Value()), wide = over() == &marker ? 3.0f : 2.0f;
  g.setColour(colour);
  g.fillRect(juce::Rectangle<float>(wide, field.getHeight()).withCentre({x, field.getCentreY()}));
  const float size = over() == &marker ? 14.0f : 11.0f;
  const float y = upper ? field.getY() + size / 2.0f : field.getBottom() - size / 2.0f;
  g.fillEllipse(juce::Rectangle<float>(size, size).withCentre({x, y}));
}

}  // namespace magpie
