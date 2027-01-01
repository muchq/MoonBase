#ifndef DOMAINS_MEDIA_APPS_STUDIO_MIXER_H
#define DOMAINS_MEDIA_APPS_STUDIO_MIXER_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

#include "domains/media/apps/studio/controls.h"
#include "domains/media/apps/studio/session.h"
#include "domains/media/libs/audio/ui/look.h"

namespace studio {

// A strip for each track that is heard, side by side, with the main one at the right. On each is
// its instrument, its effects, a knob for each bus that it could send to, where it goes, its pan,
// and its volume beside how loud it is. Each of those is in the same row on every strip.
class Mixer final : public Tracks {
 public:
  static constexpr int kTop = 3 * audio::look::kGrid;  // Of which the rest is below.
  static constexpr int kStrip = 12 * audio::look::kGrid;
  static constexpr int kSend = 3 * audio::look::kGrid;
  static constexpr int kSlot = 5 * audio::look::kGrid / 2;

  // `level` is how loud a track, or engine::kMix, is now, in decibels. `session` must outlive this.
  Mixer(Session& session, std::function<float(int)> level);
  ~Mixer() override;

  // After a change in the song.
  void Refresh();
  // Moves the meters, and the faders that follow a curve.
  void Tick();
  // Opens the name of a track to type another, where it can be seen.
  void Rename(int track);

  // How a menu is opened, beside what it is of, or under the mouse.
  std::function<void(juce::PopupMenu, juce::Component*)> show = [](juce::PopupMenu menu,
                                                                   juce::Component* from) {
    const auto options = juce::PopupMenu::Options();
    menu.showMenuAsync(from ? options.withTargetComponent(*from) : options.withMousePosition());
  };

  // Chooses a track, or adds one. Its menu is at the right button.
  void mouseDown(const juce::MouseEvent& event) override;
  void mouseDoubleClick(const juce::MouseEvent& event) override;
  // Along the strips, or through the effects and sends if it is over more than there is room for.
  void mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel) override;

 private:
  class Strip;
  struct Bus;

  void paint(juce::Graphics& g) override;
  void resized() override;
  void Place();
  void LookAt(int track);
  Strip* At(juce::Point<int> at) const;
  // Where a track is added, after the last of them.
  juce::Rectangle<int> Add() const;
  int Rack() const;  // How much the effects and the sends take, in pixels, and how much they have.
  int Room() const;

  Session& session_;
  const std::function<float(int)> level_;
  std::vector<std::unique_ptr<Strip>> strips_;  // The last is the main one.
  juce::Rectangle<int> add_;                    // Where that was last.
  int left_ = 0, down_ = 0;                     // How far along the strips, and down the rest.
  size_t buses_ = 0;
  int slots_ = 0;  // For effects, on every strip.
  int shown_ = 0;  // The one that was last brought into sight.
  int song_ = 0;   // The one that they are of, by Session::songs.
};

}  // namespace studio

#endif
