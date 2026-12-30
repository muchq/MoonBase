#include "domains/media/libs/audio/app/face.h"

#include <algorithm>

namespace audio {

juce::Rectangle<int> Raised(juce::Rectangle<int> window, juce::Rectangle<int> screen) {
  const int over = window.getBottom() - screen.getBottom();
  const int above = std::max(0, window.getY() - screen.getY());
  return window.translated(0, -std::clamp(over, 0, above));
}

Face::Face(Player& player, juce::Rectangle<int> room)
    : player_(player),
      room_(room),
      editor_(&dynamic_cast<Editor&>(*player.synth().createEditorAndMakeActive())),
      keys_(player.keyboard(), editor_->backdrop(), [this] {
        if (settings_ == nullptr)
          settings_ = std::make_unique<Settings>(player_, editor_->backdrop());
        settings_->Refresh();
        editor_->Open(*settings_);
      }) {
  addAndMakeVisible(*editor_);
  addAndMakeVisible(keys_);
  Fit();
  player_.on_change = [this] {
    if (settings_ != nullptr) settings_->Refresh();
  };
}

// The editor grows and shrinks as its rows open and shut.
void Face::childBoundsChanged(juce::Component* child) {
  if (child == editor_.get()) Fit();
}

void Face::Fit() {
  const int width = editor_->getWidth(), height = editor_->getHeight() + Keys::kHeight;
  keys_.setBounds(0, editor_->getHeight(), width, Keys::kHeight);
  const float scale =
      std::min({1.0f, static_cast<float>(room_.getWidth()) / static_cast<float>(width),
                static_cast<float>(room_.getHeight()) / static_cast<float>(height)});
  for (auto* child : getChildren()) child->setTransform(juce::AffineTransform::scale(scale));
  setSize(static_cast<int>(scale * static_cast<float>(width)),
          static_cast<int>(scale * static_cast<float>(height)));
}

Face::~Face() {
  player_.on_change = [] {};
  settings_.reset();
  player_.synth().editorBeingDeleted(editor_.get());
}

}  // namespace audio
