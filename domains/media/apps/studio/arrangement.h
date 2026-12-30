#ifndef DOMAINS_MEDIA_APPS_STUDIO_ARRANGEMENT_H
#define DOMAINS_MEDIA_APPS_STUDIO_ARRANGEMENT_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <optional>
#include <utility>

#include "domains/media/apps/studio/session.h"
#include "domains/media/apps/studio/transport.h"
#include "domains/media/libs/audio/ui/look.h"

namespace studio {

// The tracks one below another, with their clips along the song.
class Arrangement final : public juce::Component {
 public:
  static constexpr int kRuler = 3 * audio::look::kGrid;
  static constexpr int kRow = 5 * audio::look::kGrid;
  static constexpr int kHeads = 18 * audio::look::kGrid;  // The names of the tracks, at the left.
  static constexpr int kEdge = audio::look::kGrid;        // Of a clip, to stretch it by.
  static constexpr double kNearest = 128, kFarthest = 2;  // Pixels to a beat.

  // Both must outlive this.
  Arrangement(Session& session, Transport& transport);
  ~Arrangement() override;

  // After a change in either.
  void Refresh();
  // Moves the line that shows where the song is, and follows it.
  void Tick();
  void Zoom(double by);  // Around the middle.

  int XOf(double tick) const;
  double TickAt(int x) const;

  // The clip that the player clicked last, while it is still there.
  struct Chosen {
    int track;
    project::Place place;
    bool operator==(const Chosen&) const = default;
  };
  const std::optional<Chosen>& chosen() const { return chosen_; }
  void DeleteClip();
  void DuplicateClip();  // Right after itself.

  void mouseDown(const juce::MouseEvent& event) override;
  void mouseDrag(const juce::MouseEvent& event) override;
  void mouseUp(const juce::MouseEvent& event) override;
  void mouseMove(const juce::MouseEvent& event) override;
  void mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel) override;
  void mouseMagnify(const juce::MouseEvent& event, float by) override;

 private:
  class Canvas;
  class Line;

  engine::Tick Snap(double tick) const;  // To the nearest beat.
  void ZoomAround(int x, double by);
  void Stray() { strayed_ = !InSight(transport_.position()); }
  void Look(double left, int down);  // From here, as far as there is anything to see.
  bool InSight(double tick) const { return XOf(tick) >= kHeads && XOf(tick) < getWidth(); }
  // The track at this height, counted from the top. Below them all, there may be no such one.
  size_t RowAt(int y) const;
  std::optional<Chosen> ClipAt(juce::Point<int> at) const;
  bool OnEdge(const std::optional<Chosen>& clip, int x) const;
  void Change(const juce::String& what, const std::optional<project::Place>& to);
  void resized() override;

  Session& session_;
  Transport& transport_;
  double zoom_ = 16, left_ = 0;  // The tick at the left.
  int down_ = 0;                 // How many pixels of the tracks are above the top.
  int shown_ = 0;                // The track that was last brought into sight.
  bool strayed_ = false;         // The player looks elsewhere than where the song is.
  std::optional<Chosen> chosen_;
  // Where the mouse went down, and whether that was on the edge of the clip.
  double pressed_ = 0;
  bool stretches_ = false;
  std::optional<project::Place> dragged_;  // What the clip that moves or stretches would be.
  std::optional<engine::Loop> loop_;       // What the loop would be.
  std::unique_ptr<Canvas> canvas_;
  std::unique_ptr<Line> line_;
};

}  // namespace studio

#endif
