#ifndef DOMAINS_MEDIA_LIBS_AUDIO_APP_FACE_H
#define DOMAINS_MEDIA_LIBS_AUDIO_APP_FACE_H

#include <memory>

#include "domains/media/libs/audio/app/keys.h"
#include "domains/media/libs/audio/app/player.h"
#include "domains/media/libs/audio/app/settings.h"
#include "domains/media/libs/audio/ui/editor.h"

namespace audio {

// Where a window goes when it has grown under the bottom of its screen: up, but not off the top.
juce::Rectangle<int> Raised(juce::Rectangle<int> window, juce::Rectangle<int> screen);

// All that an app's window shows: the synth's editor over the keys.
class Face final : public juce::Component {
 public:
  // The player must outlive this. No larger than `room`, on a small screen.
  Face(Player& player, juce::Rectangle<int> room);
  ~Face() override;

  Editor& editor() { return *editor_; }
  Keys& keys() { return keys_; }

 private:
  void childBoundsChanged(juce::Component* child) override;
  void Fit();

  Player& player_;
  const juce::Rectangle<int> room_;
  const std::unique_ptr<Editor> editor_;
  Keys keys_;
  std::unique_ptr<Settings> settings_;  // Made when it is first wanted.
};

}  // namespace audio

#endif
