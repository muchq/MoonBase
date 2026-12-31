#ifndef DOMAINS_MEDIA_APPS_STUDIO_HEADS_H
#define DOMAINS_MEDIA_APPS_STUDIO_HEADS_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

#include "domains/media/apps/studio/session.h"
#include "domains/media/libs/audio/ui/look.h"

namespace studio {

// So that neighbours differ.
inline juce::Colour ColourOf(const audio::look::Theme& theme, size_t row) {
  return theme.caps[row % theme.caps.size()];
}

// Beside the clips of each track: its name, its instrument and how it is mixed. Under them all is
// where to add one.
class Heads final : public juce::Component {
 public:
  static constexpr int kRow = 7 * audio::look::kGrid;
  static constexpr int kWidth = 22 * audio::look::kGrid;

  // Which must outlive this.
  explicit Heads(Session& session);
  ~Heads() override;

  // Before a click on one chooses it, or adds one.
  std::function<void()> on_choose = [] {};

  // After a change in it.
  void Refresh();
  // Moves the meters, which needn't be drawn if nobody can see them.
  void Tick(bool seen);
  // How many pixels of the tracks are above the top.
  void Scroll(int down);
  // What the meter of a track shows, in decibels.
  float level(int track) const;

  // Chooses a track, or adds one.
  void mouseDown(const juce::MouseEvent& event) override;

 private:
  class Head;

  void paint(juce::Graphics& g) override;

  Session& session_;
  std::vector<std::unique_ptr<Head>> heads_;
  int down_ = 0;
  int song_ = 0;  // The one that they are of, by Session::songs.
};

}  // namespace studio

#endif
