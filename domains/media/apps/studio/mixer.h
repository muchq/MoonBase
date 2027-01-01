#ifndef DOMAINS_MEDIA_APPS_STUDIO_MIXER_H
#define DOMAINS_MEDIA_APPS_STUDIO_MIXER_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <algorithm>
#include <functional>
#include <memory>
#include <vector>

#include "domains/media/apps/studio/controls.h"
#include "domains/media/apps/studio/meter.h"
#include "domains/media/apps/studio/session.h"
#include "domains/media/apps/studio/slots.h"
#include "domains/media/libs/audio/ui/look.h"

namespace studio {

// A strip for each track that is heard, side by side, with the main one at the right. On each is
// its instrument, its effects, a knob for each bus that it could send to, where it goes, its pan,
// and its volume beside how loud it is. Each of those is in the same row on every strip.
class Mixer final : public Tracks {
 public:
  static constexpr int kTop = 3 * audio::look::kGrid;  // Of which the rest is below.
  static constexpr int kDivider = audio::look::kGrid;  // The same, under the tracks.
  static constexpr int kStrip = 12 * audio::look::kGrid;
  static constexpr int kSend = 3 * audio::look::kGrid;
  static constexpr int kSlot = 5 * audio::look::kGrid / 2;
  // With one and a half of its effects and of its sends.
  static constexpr int kLeast =
      kDivider + 53 * audio::look::kGrid / 2 + 3 * kSlot / 2 + 3 * kSend / 2;

  // `meter` is how loud a track, or engine::kMix, is now and has been. `session` must outlive this.
  Mixer(Session& session, std::function<Meter(int)> meter);
  ~Mixer() override;

  // After a change in the song.
  void Refresh();
  // Moves the meters, and the faders that follow a curve.
  void Tick();
  // How much is above the strips, from when it is next placed.
  void SetTop(int top) { top_ = top; }
  // Before the player chooses a track, or adds one.
  std::function<void()> on_choose = [] {};
  // When the player has seen how loud they have been.
  std::function<void()> on_forget = [] {};
  // Opens the name of a track to type another, where it can be seen.
  void Rename(int track);

  // How a menu is opened, beside what it is of, or under the mouse.
  std::function<void(juce::PopupMenu, juce::Component*)> show =
      [](juce::PopupMenu menu, juce::Component* from) { menu.showMenuAsync(Beside(from)); };

  // Chooses a track, or adds one. Its menu is at the right button.
  void mouseDown(const juce::MouseEvent& event) override;
  void mouseDoubleClick(const juce::MouseEvent& event) override;
  // Along the strips, or through the effects and sends if it is over more than there is room for.
  void mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel) override;
  void mouseMagnify(const juce::MouseEvent&, float) override {}  // Or the tracks would have it.

 private:
  class Strip;
  struct Bus;

  void paint(juce::Graphics& g) override;
  void resized() override;
  void Place();
  void Choose(int track);
  void LookAt(int track);
  Strip* At(juce::Point<int> at) const;
  // Where a track is added, after the last of them.
  juce::Rectangle<int> Add() const;
  // The effects, or the sends. What has no room scrolls.
  struct Pane {
    int all = 0, room = 0, down = 0;  // In pixels.
    void Scroll(int by) { down = std::clamp(down + by, 0, all - room); }
  };
  void FitPanes();

  Session& session_;
  const std::function<Meter(int)> meter_;
  int top_ = kTop;
  std::vector<std::unique_ptr<Strip>> strips_;  // The last is the main one.
  juce::Rectangle<int> add_;                    // Where that was last.
  int left_ = 0;                                // How far along the strips.
  Pane fx_, sends_;
  int shown_ = 0;  // The one that was last brought into sight.
  int song_ = 0;   // The one that they are of, by Session::songs.
};

}  // namespace studio

#endif
