#include "domains/media/apps/billionaire/envelope_curve.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>

#include "domains/media/libs/audio/ui/look.h"

namespace billionaire {
namespace {

using audio::look::kGrid;

constexpr float kHold = 0.5f;  // How long the note is held, where 1 is the longest stage.

}  // namespace

EnvelopeCurve::EnvelopeCurve(juce::AudioProcessorValueTreeState& state, const id::Operator& ids,
                             int width, juce::Colour colour)
    : Control(*state.getParameter(ids.attack), "Envelope"),
#define STAGE(id)                                           \
  {                                                         \
    *state.getParameter(id), {                              \
      *state.getParameter(id), [this](float) { repaint(); } \
    }                                                       \
  }
      attack_ STAGE(ids.attack),
      decay_ STAGE(ids.decay),
      sustain_ STAGE(ids.sustain),
      release_ STAGE(ids.release),
#undef STAGE
      colour_(colour) {
  setComponentID(juce::String(ids.attack) + " curve");
  setMouseCursor(juce::MouseCursor::DraggingHandCursor);
  setSize(width, audio::kControlHeight);
}

juce::Rectangle<float> EnvelopeCurve::Area() const {
  return Body().toFloat().reduced(static_cast<float>(kGrid), 0.5f * kGrid);
}

juce::Point<float> EnvelopeCurve::At(Handle handle) const {
  const auto area = Area();
  const float stage = area.getWidth() / (3.0f + kHold);
  float x = area.getX() + stage * attack_.parameter.getValue();
  if (handle == kAttack) return {x, area.getY()};
  x += stage * decay_.parameter.getValue();
  if (handle == kDecay)
    return {x, area.getBottom() - area.getHeight() * sustain_.parameter.getValue()};
  return {x + stage * (kHold + release_.parameter.getValue()), area.getBottom()};
}

std::optional<EnvelopeCurve::Handle> EnvelopeCurve::Under(juce::Point<int> at) const {
  std::optional<Handle> nearest;
  float least = 1.75f * kGrid;
  for (Handle handle : {kDecay, kAttack, kRelease}) {  // The first of any that meet.
    const float away = At(handle).getDistanceFrom(at.toFloat());
    if (away >= least) continue;
    least = away;
    nearest = handle;
  }
  return nearest;
}

void EnvelopeCurve::mouseMove(const juce::MouseEvent& event) {
  over_ = Under(event.getPosition());
  repaint();
}

void EnvelopeCurve::mouseExit(const juce::MouseEvent&) {
  over_.reset();
  repaint();
}

void EnvelopeCurve::mouseDown(const juce::MouseEvent& event) {
  over_ = Under(event.getPosition());
  if (!over_) return;
  grip_ = At(*over_) - event.position;
  for (Stage* stage : {&attack_, &decay_, &sustain_, &release_}) stage->attachment.beginGesture();
}

void EnvelopeCurve::Set(Stage& stage, float along) {
  stage.attachment.setValueAsPartOfGesture(
      stage.parameter.convertFrom0to1(std::clamp(along, 0.0f, 1.0f)));
}

void EnvelopeCurve::mouseDrag(const juce::MouseEvent& event) {
  if (!over_) return;
  const auto area = Area();
  const float stage = area.getWidth() / (3.0f + kHold);
  const auto to = event.position + grip_;
  if (*over_ == kAttack) {
    Set(attack_, (to.x - area.getX()) / stage);
  } else if (*over_ == kDecay) {
    Set(decay_, (to.x - At(kAttack).x) / stage);
    Set(sustain_, (area.getBottom() - to.y) / area.getHeight());
  } else {
    Set(release_, (to.x - At(kDecay).x) / stage - kHold);
  }
}

void EnvelopeCurve::mouseUp(const juce::MouseEvent& event) {
  if (!over_) return;
  for (Stage* stage : {&attack_, &decay_, &sustain_, &release_}) stage->attachment.endGesture();
  mouseMove(event);
}

void EnvelopeCurve::mouseDoubleClick(const juce::MouseEvent& event) {
  const auto handle = Under(event.getPosition());
  const auto reset = [](Stage& stage) {
    stage.attachment.setValueAsCompleteGesture(
        stage.parameter.convertFrom0to1(stage.parameter.getDefaultValue()));
  };
  if (handle == kAttack) reset(attack_);
  if (handle == kRelease) reset(release_);
  if (handle != kDecay) return;
  reset(decay_);
  reset(sustain_);
}

void EnvelopeCurve::DrawReading(juce::Graphics& g, juce::Rectangle<int> area) {
  juce::StringArray reading;
  const auto add = [&](const Stage& stage, const char* name) {
    reading.add(name + juce::String(" ") + stage.parameter.getCurrentValueAsText());
  };
  if (over_ == kAttack) add(attack_, "Attack");
  if (over_ == kDecay) {
    add(decay_, "Decay");
    add(sustain_, "Sustain");
  }
  if (over_ == kRelease) add(release_, "Release");
  const auto& theme = audio::look::ThemeOf(*this);
  audio::DrawText(g, theme, reading.isEmpty() ? "Drag a corner" : reading.joinIntoString(", "),
                  theme.muted, area, juce::Justification::centred);
}

void EnvelopeCurve::paintOverChildren(juce::Graphics& g) {
  const auto& theme = audio::look::ThemeOf(*this);
  g.setColour(theme.well);
  g.fillRoundedRectangle(Body().toFloat(), 6.0f);

  const auto area = Area();
  const auto top = At(kAttack), corner = At(kDecay), end = At(kRelease);
  const juce::Point<float> let_go(corner.x + area.getWidth() * kHold / (3.0f + kHold), corner.y);
  juce::Path path;
  path.startNewSubPath(area.getBottomLeft());
  // Each stage is quick to begin with, as the sound's are.
  const auto fall = [&](juce::Point<float> from, juce::Point<float> to) {
    path.quadraticTo({std::lerp(from.x, to.x, 0.3f), std::lerp(from.y, to.y, 0.9f)}, to);
  };
  fall(area.getBottomLeft(), top);
  fall(top, corner);
  path.lineTo(let_go);
  fall(let_go, end);
  auto under = path;
  under.closeSubPath();
  g.setColour(colour_.withAlpha(0.3f));
  g.fillPath(under);
  g.setColour(colour_);
  g.strokePath(path, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved));
  for (Handle handle : {kAttack, kDecay, kRelease}) {
    const float size = over_ == handle ? 12.0f : 9.0f;
    const auto dot = juce::Rectangle<float>(size, size).withCentre(At(handle));
    g.setColour(over_ == handle ? theme.ink : colour_);
    g.fillEllipse(dot);
    g.setColour(theme.edge);
    g.drawEllipse(dot, 1.5f);
  }
}

}  // namespace billionaire
