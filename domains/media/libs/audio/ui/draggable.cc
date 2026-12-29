#include "domains/media/libs/audio/ui/draggable.h"

#include <algorithm>
#include <utility>

namespace audio {

Draggable::~Draggable() {
  if (start_) over_->attachment.endGesture();
}

Draggable::Handle& Draggable::AddHandle(juce::RangedAudioParameter& parameter, Dragged dragged,
                                        Way way) {
  return *handles_.emplace_back(
      new Handle{parameter, {parameter, [this](float) { repaint(); }}, std::move(dragged), way});
}

bool Draggable::hitTest(int x, int y) {
  return start_ || Under(juce::Point<int>(x, y).toFloat()) != nullptr;
}

void Draggable::Tell() {
  if (over_ == nullptr) {
    setMouseCursor(juce::MouseCursor::NormalCursor);
    return on_hint({});
  }
  const bool up = over_->way == Way::kUp;
  setMouseCursor(up ? juce::MouseCursor::UpDownResizeCursor
                    : juce::MouseCursor::LeftRightResizeCursor);
  on_hint(over_->parameter.getName(32) + " " + over_->parameter.getCurrentValueAsText() +
          juce::String(juce::CharPointer_UTF8(up ? " \u00b7 drag \u2195" : " \u00b7 drag \u2194")) +
          juce::String(juce::CharPointer_UTF8(" \u00b7 double-click to reset")));
}

// A second finger can do any of these three while the first one drags.
void Draggable::mouseMove(const juce::MouseEvent& event) {
  if (start_) return;
  over_ = Under(event.position);
  Tell();
}

void Draggable::mouseExit(const juce::MouseEvent&) {
  if (start_) return;
  over_ = nullptr;
  Tell();
}

void Draggable::mouseDown(const juce::MouseEvent& event) {
  if (start_) return;
  over_ = Under(event.position);
  if (over_ == nullptr) return;
  start_ = over_->Value();
  over_->attachment.beginGesture();
}

void Draggable::mouseDrag(const juce::MouseEvent& event) {
  if (!start_) return;
  const auto& range = over_->parameter.getNormalisableRange();
  const int moved = over_->way == Way::kUp ? -event.getDistanceFromDragStartY()
                                           : event.getDistanceFromDragStartX();
  over_->attachment.setValueAsPartOfGesture(
      std::clamp(over_->dragged(*start_, static_cast<float>(moved)), range.start, range.end));
  Tell();
}

void Draggable::mouseUp(const juce::MouseEvent& event) {
  if (!start_) return;
  over_->attachment.endGesture();
  start_.reset();
  mouseMove(event);
}

void Draggable::mouseDoubleClick(const juce::MouseEvent& event) {
  if (Handle* const handle = Under(event.position))
    handle->attachment.setValueAsCompleteGesture(
        handle->parameter.convertFrom0to1(handle->parameter.getDefaultValue()));
}

}  // namespace audio
