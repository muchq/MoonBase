#ifndef DOMAINS_MEDIA_APPS_STUDIO_HEADS_H
#define DOMAINS_MEDIA_APPS_STUDIO_HEADS_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

#include "domains/media/apps/studio/controls.h"
#include "domains/media/apps/studio/lane.h"
#include "domains/media/apps/studio/meter.h"
#include "domains/media/apps/studio/session.h"
#include "domains/media/apps/studio/slots.h"
#include "domains/media/libs/audio/ui/look.h"

namespace studio {

// Beside the clips of each track: its name, its plug-ins and how it is mixed. Beside its lane, if
// that is open, is what that shows. Under them are all of them together, and where to add a track.
class Heads final : public Tracks {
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
  float level(int track) const { return meter(track).decibels(); }
  Meter meter(int track) const;
  void ForgetTops();  // Of all the meters.

  // What a right-click on a track opens, or on engine::kMix.
  juce::PopupMenu MenuOf(int track);
  // Opens the name of a track to type another.
  void Rename(int track);

  // How a menu is opened, beside what it is of, or under the mouse.
  std::function<void(juce::PopupMenu, juce::Component*)> show =
      [](juce::PopupMenu menu, juce::Component* from) { menu.showMenuAsync(Beside(from)); };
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
