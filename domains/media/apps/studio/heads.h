#ifndef DOMAINS_MEDIA_APPS_STUDIO_HEADS_H
#define DOMAINS_MEDIA_APPS_STUDIO_HEADS_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

#include "domains/media/apps/studio/lane.h"
#include "domains/media/apps/studio/session.h"
#include "domains/media/libs/audio/ui/look.h"

namespace studio {

// So that neighbours differ.
inline juce::Colour ColourOf(const audio::look::Theme& theme, size_t row) {
  return theme.caps[row % theme.caps.size()];
}

// Puts each kind of track that can be added in a menu.
void AddTracks(juce::PopupMenu& menu, Session& session);

// Beside the clips of each track: its name, its instrument and how it is mixed. Beside its lane, if
// that is open, is what that shows. Under them are all of them together, and where to add a track.
class Heads final : public juce::Component {
 public:
  static constexpr int kRow = Rows::kHeight;
  static constexpr int kWidth = 22 * audio::look::kGrid;

  // Both must outlive this.
  Heads(Session& session, Rows& rows);
  ~Heads() override;

  // Before a click on one chooses it, or adds one.
  std::function<void()> on_choose = [] {};

  // After a change in either.
  void Refresh();
  // Moves the meters, which needn't be drawn if nobody can see them.
  void Tick(bool seen);
  // How many pixels of the tracks are above the top.
  void Scroll(int down);
  // What the meter of a track shows, in decibels.
  float level(int track) const;

  // What a right-click on a track opens, or on engine::kMix.
  juce::PopupMenu MenuOf(int track);
  // Opens the name of a track to type another.
  void Rename(int track);

  // How that is opened.
  std::function<void(const juce::PopupMenu&)> show = [](juce::PopupMenu menu) {
    menu.showMenuAsync(juce::PopupMenu::Options().withMousePosition());
  };
  // Chooses a track, or adds one. Its menu is at the right button.
  void mouseDown(const juce::MouseEvent& event) override;
  void mouseDoubleClick(const juce::MouseEvent& event) override;

 private:
  class Head;

  void paint(juce::Graphics& g) override;

  Session& session_;
  Rows& rows_;
  std::vector<std::unique_ptr<Head>> heads_;
  int down_ = 0;
  int bottom_ = 0;  // Of the last of them.
  int song_ = 0;    // The one that they are of, by Session::songs.
};

}  // namespace studio

#endif
