#ifndef DOMAINS_MEDIA_APPS_STUDIO_LANE_H
#define DOMAINS_MEDIA_APPS_STUDIO_LANE_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <string>

#include "domains/media/apps/studio/ruler.h"
#include "domains/media/apps/studio/session.h"
#include "domains/media/libs/audio/ui/look.h"
#include "domains/media/libs/engine/curve.h"

namespace studio {

juce::String VolumeText(double decibels);
juce::String PanText(double pan);

// What a curve moves: the volume or the pan of a track, or a parameter of a plug-in on it.
struct Target {
  enum class Kind { kVolume, kPan, kParameter };
  Kind kind = Kind::kVolume;
  int plugin = 0;              // As project::PluginOf has it.
  std::string parameter = {};  // By its ID.

  bool operator==(const Target&) const = default;
};
// The one that `track` has for it, which is empty if there is none.
const engine::Curve& CurveOf(const project::Track& track, const Target& target);
void SetCurve(project::Track& track, const Target& target, engine::Curve curve);
// Its name, and that of the plug-in that has it, if one does.
struct Name {
  juce::String name, plugin;
  bool operator==(const Name&) const = default;
};
Name NameOf(const Session& session, const Target& target);

// Where each track is, from the top of the first, as some have a lane with a curve under them. It
// isn't part of the song.
class Rows {
 public:
  static constexpr int kHeight = 7 * audio::look::kGrid;  // Of a track, and of a lane.

  // After a lane opens, closes or shows another curve.
  std::function<void()> on_change = [] {};

  bool open(int track) const { return lanes_.contains(track); }
  void Open(int track, const Target& target = {});
  void Close(int track);
  void CloseAll() { lanes_.clear(); }  // Says nothing, for as another song opens.
  // What the lane of `track` shows, which is its volume if there is no longer what it was opened
  // for.
  Target Shown(const Session& session, const project::Track& track) const;

  int HeightOf(int track) const { return open(track) ? 2 * kHeight : kHeight; }
  // The top of a track, or for the number of them the bottom of the last.
  int TopOf(const project::Project& song, size_t row) const;
  // The track at a height, or further on if it is below them all.
  size_t At(const project::Project& song, int y) const;

 private:
  std::map<int, Target> lanes_;  // By track.
};

// Chooses what the lane of a track shows, or clears its curve. Those that have one have a dot.
// Both must outlive it.
juce::PopupMenu LaneMenu(Session& session, Rows& rows, int track);

// The curve of a track, to draw. A click where there is no point adds one, and a drag moves it.
class Lane final : public juce::Component {
 public:
  static constexpr int kReach = 6;  // How far from a point a click still is on it.

  // All must outlive this. The ruler's `x` is the left of this.
  Lane(Session& session, const Rows& rows, const Ruler& ruler, int track);

  // Before a point is chosen.
  std::function<void()> on_choose = [] {};

  // After a change in the song or the rows.
  void Refresh();

  int track() const { return track_; }
  // The point that was clicked last, while it is still there.
  const std::optional<size_t>& chosen() const { return chosen_; }
  void Unchoose();
  void Delete();
  // What it shows, with what a drag has made of it so far.
  const engine::Curve& curve() const { return drag_ ? drag_->curve : curve_; }
  juce::Point<int> PlaceOf(const engine::Point& point) const;

  void mouseDown(const juce::MouseEvent& event) override;
  void mouseDrag(const juce::MouseEvent& event) override;
  void mouseUp(const juce::MouseEvent& event) override;

 private:
  struct Drag {
    engine::Curve curve;
    engine::Tick from;  // Where the point was.
    double value;       // Of the point, before it is rounded.
    int y;              // Of the mouse, the last time.
    bool adds, moves;   // Moves once the hand has done more than shake.
  };

  void Change(const juce::String& what, engine::Curve to);
  int YOf(double value) const;
  void paint(juce::Graphics& g) override;

  Session& session_;
  const Rows& rows_;
  const Ruler& ruler_;
  const int track_;
  Target target_;
  engine::Curve curve_;
  std::optional<size_t> chosen_;
  std::optional<Drag> drag_;
};

}  // namespace studio

#endif
