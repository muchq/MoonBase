#ifndef DOMAINS_MEDIA_APPS_STUDIO_ARRANGEMENT_H
#define DOMAINS_MEDIA_APPS_STUDIO_ARRANGEMENT_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/media/apps/studio/controls.h"
#include "domains/media/apps/studio/heads.h"
#include "domains/media/apps/studio/lane.h"
#include "domains/media/apps/studio/mixer.h"
#include "domains/media/apps/studio/roll.h"
#include "domains/media/apps/studio/ruler.h"
#include "domains/media/apps/studio/session.h"
#include "domains/media/apps/studio/transport.h"
#include "domains/media/apps/studio/waves.h"
#include "domains/media/libs/audio/ui/look.h"

namespace studio {

enum class Layout { kTracks, kBoth, kMixer };

// The tracks one below another, with their clips and their curves along the song, and the mixer
// under them or in their place.
class Arrangement final : public juce::Component, public juce::FileDragAndDropTarget {
 public:
  static constexpr int kRuler = Ruler::kHeight;
  static constexpr int kRow = Heads::kRow;
  static constexpr int kHeads = Heads::kWidth;            // At the left.
  static constexpr int kLeast = kRuler + 2 * kRow;        // Of the tracks over the mixer.
  static constexpr double kNearest = 128, kFarthest = 2;  // Pixels to a beat.

  // Both must outlive this.
  Arrangement(Session& session, Transport& transport);
  ~Arrangement() override;

  // After a change in either.
  void Refresh();
  // Moves the meters and the line that shows where the song is, and follows it.
  void Tick();
  void Zoom(double by);  // What shows, around the middle.

  int XOf(double tick) const { return ruler_.XOf(tick); }
  double TickAt(int x) const { return ruler_.TickAt(x); }

  // The clip that the player clicked last, while it is still there.
  using Chosen = Spot;
  const std::optional<Chosen>& chosen() const { return chosen_; }
  void DeleteClip();
  void DuplicateClip();  // Right after itself.
  void BounceClip();     // To a track of its own.
  bool can_bounce() const { return chosen_ && session_.CanBounce(chosen_->track); }
  // So that what is written in it is only in this place.
  void UnlinkClip();
  bool linked() const;  // Whether it is in other places.
  // The second part is chosen then. Notes that are written in one aren't in the other.
  void SplitClip(engine::Tick at);
  bool can_split(engine::Tick at) const;
  bool has_notes() const;  // Or it is audio, or there is none.

  // Whether one of a curve is chosen, which no clip is at the same time.
  bool point() const;
  void DeletePoint();

  // The time that the player selected, on every track. It isn't part of the song.
  const std::optional<engine::Loop>& selection() const { return selection_; }

  // What a right-click here opens, which chooses the clip or the track that it is about.
  juce::PopupMenu MenuAt(juce::Point<int> at);
  std::function<void(juce::PopupMenu, juce::Point<int>)> show = [](juce::PopupMenu menu,
                                                                   juce::Point<int>) {
    menu.showMenuAsync(juce::PopupMenu::Options().withMousePosition());
  };

  // Instead of the tracks, those of the clip that is chosen.
  void RenameTrack();  // The chosen one, where it can be seen.
  void ShowNotes(bool show);
  // With only the mixer, no clip or point is chosen, as the keys that change one would do that out
  // of sight.
  void Show(Layout layout);
  Layout layout() const { return layout_; }
  // Whether the mixer can be seen, which the roll covers.
  bool mixing() const { return layout_ != Layout::kTracks && !roll_.spot(); }
  void ToggleMixer();  // As high as it was last.
  void ExpandMixer();  // Over the tracks, or back under them.
  // That, and how high the mixer is under the tracks, for the next time.
  juce::String Kept() const;
  void Restore(const juce::String& kept);
  // Once the player has changed either.
  std::function<void()> on_layout = [] {};
  Mixer& mixer() { return mixer_; }
  Roll& roll() { return roll_; }
  const Heads& heads() const { return heads_; }
  Heads& heads() { return heads_; }
  Rows& rows() { return rows_; }

  void mouseDown(const juce::MouseEvent& event) override;
  void mouseDrag(const juce::MouseEvent& event) override;
  void mouseUp(const juce::MouseEvent& event) override;
  // Opens a clip, or a new one where there is none.
  void mouseDoubleClick(const juce::MouseEvent& event) override;
  void mouseMove(const juce::MouseEvent& event) override;
  void mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel) override;
  void mouseMagnify(const juce::MouseEvent& event, float by) override;

  // Sound files go on the audio track that they are dropped on, or on new ones.
  bool isInterestedInFileDrag(const juce::StringArray& files) override;
  void fileDragEnter(const juce::StringArray& files, int x, int y) override {
    fileDragMove(files, x, y);
  }
  void fileDragMove(const juce::StringArray& files, int x, int y) override;
  void fileDragExit(const juce::StringArray& files) override;
  void filesDropped(const juce::StringArray& files, int x, int y) override;

 private:
  class Canvas;
  class Divider;
  class Expand;

  void AddClip(int track, double tick);  // As much of its bar as is free, and chooses it.
  engine::Tick Beat(double tick) const;  // The nearest.
  engine::MeterMap Meters() const { return engine::MeterMap(session_.song().meters); }
  void ZoomAround(int x, double by);
  void Stray() { strayed_ = !InSight(transport_.position()); }
  void LookAtTrack();                // The chosen one, if any of it is out of sight.
  void Look(double left, int down);  // From here, as far as there is anything to see.
  bool InSight(double tick) const { return XOf(tick) >= kHeads && XOf(tick) < getWidth(); }
  // Of each track that has one open, where it is.
  void PlaceLanes();
  // The part of this that has the tracks.
  juce::Rectangle<int> Top() const;
  void Choose(const std::optional<Chosen>& clip);  // And no point.
  // The track at this height, counted from the top. Below them all, there may be no such one.
  size_t RowAt(int y) const;
  std::optional<Chosen> ClipAt(juce::Point<int> at) const;
  enum class Edge { kNone, kStart, kEnd };
  static Edge EdgeAt(int x, int start, int end);
  Edge EdgeOf(const std::optional<Chosen>& clip, int x) const;
  // Where a clip ends on the screen, where the shortest can still be clicked.
  static constexpr int kNarrowest = 6;
  int EndOf(const project::Place& place) const;
  const project::Clip* ClipOf(const Chosen& chosen) const;
  // What a drag of that edge to `to` makes of the chosen clip.
  project::Place Stretched(double to, bool snaps) const;
  struct Drop {
    std::optional<size_t> row;  // Of the audio track, if it is over one.
    engine::Tick at;
    bool operator==(const Drop&) const = default;
  };
  Drop DropAt(juce::Point<int> at) const;
  // What a drag from here does to the loop.
  enum class Grip { kDraw, kMove, kStart, kEnd };
  Grip GripAt(juce::Point<int> at) const;
  void Change(const juce::String& what, const std::optional<project::Place>& to);
  void resized() override;

  Session& session_;
  Transport& transport_;
  Ruler ruler_{kHeads};
  int down_ = 0;          // How many pixels of the tracks are above the top.
  int shown_ = 0;         // The track that was last brought into sight.
  bool playing_ = false;  // As of the last Tick.
  bool strayed_ = false;  // The player looks elsewhere than where the song is.
  std::optional<Chosen> chosen_;
  // Where the mouse went down, and which edge of the clip that was on.
  double pressed_ = 0;
  Edge edge_ = Edge::kNone;
  std::optional<Drop> drop_;               // Where files that are over this would go.
  std::optional<project::Place> dragged_;  // What the clip that moves or stretches would be.
  std::optional<engine::Loop> loop_;       // What the loop would be.
  Grip grip_ = Grip::kDraw;
  std::optional<engine::Loop> selection_;
  // Whether a drag would select, and whether one does.
  bool selects_ = false, selecting_ = false;
  int song_ = 0;  // The one that was last shown, by Session::songs.
  Rows rows_;
  Waves waves_;
  // The knobs that the player took hold of since the last Tick, by plug-in.
  std::set<std::pair<int, std::string>> touched_;
  std::unique_ptr<Canvas> canvas_;
  juce::Component strip_;  // Where the lanes are, below the ruler.
  std::vector<std::unique_ptr<Lane>> lanes_;
  Heads heads_;
  Line line_;
  Mixer mixer_;
  std::unique_ptr<Divider> divider_;
  std::unique_ptr<Expand> expand_;
  Layout layout_ = Layout::kTracks;
  int height_ = 45 * audio::look::kGrid;  // Of the mixer under the tracks, if it has the room.
  bool full_ = false;                     // Whether it was over the tracks last.
  Switch mixer_key_;                      // In the corner over the heads.
  Roll roll_;
};

}  // namespace studio

#endif
