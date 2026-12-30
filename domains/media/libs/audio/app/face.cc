#include "domains/media/libs/audio/app/face.h"

#include <algorithm>

namespace audio {

Face::Face(Player& player, juce::Rectangle<int> room)
    : player_(player),
      editor_(&dynamic_cast<Editor&>(*player.synth().createEditorAndMakeActive())),
      keys_(player.keyboard(), editor_->backdrop(), [this] {
        if (settings_ == nullptr)
          settings_ = std::make_unique<Settings>(player_, editor_->backdrop());
        settings_->Refresh();
        editor_->Open(*settings_);
      }) {
  addAndMakeVisible(*editor_);
  addAndMakeVisible(keys_);
  const int width = editor_->getWidth(), height = editor_->getHeight() + Keys::kHeight;
  keys_.setBounds(0, editor_->getHeight(), width, Keys::kHeight);
  const float scale =
      std::min({1.0f, static_cast<float>(room.getWidth()) / static_cast<float>(width),
                static_cast<float>(room.getHeight()) / static_cast<float>(height)});
  for (auto* child : getChildren()) child->setTransform(juce::AffineTransform::scale(scale));
  setSize(static_cast<int>(scale * static_cast<float>(width)),
          static_cast<int>(scale * static_cast<float>(height)));
  player_.on_change = [this] {
    if (settings_ != nullptr) settings_->Refresh();
  };
}

Face::~Face() {
  player_.on_change = [] {};
  settings_.reset();
  player_.synth().editorBeingDeleted(editor_.get());
}

}  // namespace audio
