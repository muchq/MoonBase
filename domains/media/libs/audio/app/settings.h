#ifndef DOMAINS_MEDIA_LIBS_AUDIO_APP_SETTINGS_H
#define DOMAINS_MEDIA_LIBS_AUDIO_APP_SETTINGS_H

#include <array>
#include <functional>
#include <memory>
#include <vector>

#include "domains/media/libs/audio/app/player.h"
#include "domains/media/libs/audio/ui/sheet.h"

namespace audio {

// Where an app plays, how quickly, and what plays it. A page over the editor, like About.
class Settings final : public Sheet {
 public:
  Settings(Player& player, look::Backdrop& backdrop);

  juce::PopupMenu Outputs();
  juce::PopupMenu Buffers();
  juce::PopupMenu Inputs();

  // Whether there is sound, in words.
  juce::String Status() const;
  // After a change in the player.
  void Refresh();

  // Where they go, and whether to draw them.
  std::vector<juce::Rectangle<int>> Words() const;
  bool words = true;

 private:
  struct Row {
    juce::String name;
    std::unique_ptr<Key> key;
    juce::Rectangle<int> area;
  };

  void Arrange(juce::Rectangle<int> area, look::Backdrop::Layout& layout) override;
  void DrawWords(juce::Graphics& g) override;

  Player& player_;
  std::array<juce::String, 3> shown_;  // On the key of each row.
  std::array<Row, 3> rows_;
  juce::Rectangle<int> title_, status_;
};

}  // namespace audio

#endif
