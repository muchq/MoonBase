#ifndef DOMAINS_MEDIA_APPS_STUDIO_ROLL_H
#define DOMAINS_MEDIA_APPS_STUDIO_ROLL_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <tuple>

#include "domains/media/apps/studio/ruler.h"
#include "domains/media/apps/studio/session.h"
#include "domains/media/apps/studio/slots.h"
#include "domains/media/apps/studio/transport.h"
#include "domains/media/libs/audio/ui/controls.h"
#include "domains/media/libs/audio/ui/look.h"

namespace studio {

// A clip in one of its places.
struct Spot {
  int track;
  project::Place place;
  bool operator==(const Spot&) const = default;
};

// The notes of one clip, by key and along the song. Two that are the same are one here, as they
// sound like one.
class Roll final : public juce::Component {
 public:
  static constexpr int kHeader = 4 * audio::look::kGrid;
  static constexpr int kTop = kHeader + Ruler::kHeight;
  static constexpr int kPiano = 6 * audio::look::kGrid;   // The keys, at the left.
  static constexpr int kKey = 10;                         // The height of each.
  static constexpr double kNearest = 512, kFarthest = 8;  // Pixels to a beat.
  static constexpr engine::Tick kShortest = engine::kTicksPerBeat / 32;
  static constexpr int kChannel = 3;  // Of what it plays as the mouse goes down. See audio::Keys.

  // Both must outlive this.
  Roll(Session& session, Transport& transport);
  ~Roll() override;

  // It shows only while there is a clip to show, on the track that is chosen, and not to record: a
  // take is another clip.
  void Open(const Spot& spot);
  void Close();
  // The clip that is open, wherever it has moved to.
  const std::optional<Spot>& spot() const { return spot_; }

  // After a change in either.
  void Refresh();
  void Tick();  // Moves the line that shows where the song is.
  void Zoom(double by);

  // By where the clip starts in the song, whatever the place has of it.
  int XOf(engine::Tick tick) const { return ruler_.XOf(static_cast<double>(First() + tick)); }
  double TickAt(int x) const { return ruler_.TickAt(x) - static_cast<double>(First()); }
  int YOf(int key) const { return kTop + (127 - key) * kKey - down_; }

  using Less = decltype([](const engine::Note& a, const engine::Note& b) {
    return std::tie(a.start, a.key, a.length, a.velocity) <
           std::tie(b.start, b.key, b.length, b.velocity);
  });
  using Notes = std::set<engine::Note, Less>;
  const Notes& chosen() const { return chosen_; }
  bool empty() const;  // Without a note to choose.
  void ChooseAll();
  void ChooseNone();
  void Delete();
  void Copy();
  void Cut();
  bool can_paste() const { return ClipOf() != nullptr && !copied_.empty(); }
  // What was copied, in this clip or another, as far from the grid as it was. At the song's line if
  // that is on the clip, or where the clip begins to be heard. What would be past the end is left
  // out if the clip can't grow.
  void Paste();
  // A copy of those that are chosen, right after them.
  void Duplicate();
  // Moves them by steps of the grid, as far as there is room, and by keys if all have room. One
  // step to Undo for as long as the same ones are nudged.
  void Nudge(int steps, int keys);
  // Each that is chosen, or all if none is, begins on the nearest line of the grid.
  void Quantize();

  // One click with it draws a note, where the cursor takes two. With Shift it still drags around
  // notes.
  bool pencil() const { return pencil_; }
  void SetPencil(bool pencil);

  engine::Tick grid() const { return grid_; }
  juce::PopupMenu Grids();
  const juce::String& words() const { return words_; }

  // What a right-click here opens, which chooses the note that is there.
  juce::PopupMenu MenuAt(juce::Point<int> at);
  // How a menu is opened, beside what it is of, or under the mouse.
  TrackSlots::Open show = [](juce::PopupMenu menu, juce::Component* from) {
    menu.showMenuAsync(Beside(from));
  };

  void mouseDown(const juce::MouseEvent& event) override;
  void mouseDrag(const juce::MouseEvent& event) override;
  void mouseUp(const juce::MouseEvent& event) override;
  void mouseMove(const juce::MouseEvent& event) override;
  void mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel) override;
  void mouseMagnify(const juce::MouseEvent& event, float by) override;

 private:
  class Canvas;
  enum class Drag { kNone, kDraw, kMove, kStretch, kAround, kKeys, kGoTo };

  // Null if it has gone.
  const project::Track* TrackOf() const;
  const project::Clip* ClipOf() const;
  engine::Tick First() const { return spot_ ? spot_->place.start - spot_->place.offset : 0; }
  engine::Tick End() const;  // Of what can be written on.
  engine::MeterMap Meters() const { return engine::MeterMap(session_.song().meters); }
  // From the start of the clip, on the grid unless `free`.
  engine::Tick SnapTo(double tick, bool free) const;
  // The line of the grid that is nearest to a tick of the clip, both from its start.
  engine::Tick LineAt(engine::Tick tick) const;
  engine::Tick LastStep() const;
  bool GoesRound() const;          // From its end to its start, as it plays.
  engine::Tick MostRight() const;  // How far the chosen ones can move.
  // Where the song's line is, if that is on the clip.
  std::optional<double> Playing() const;
  // Begins to draw one.
  void Draw(juce::Point<int> at, bool free);
  // Ends a drag, or a click, which with `adds` leaves the others chosen.
  void Finish(bool adds);
  std::optional<engine::Note> NoteAt(juce::Point<int> at) const;
  bool OnEdge(const engine::Note& note, int x) const;
  int KeyAt(int y) const;
  Notes Around() const;  // What is chosen, with what the mouse has been dragged around.
  engine::Note Dragged(engine::Note note) const;
  // Has the clip reach as far as `reach`, if it can grow.
  void Replace(const juce::String& what, const Notes& gone, const Notes& come, engine::Tick reach,
               int group = 0);
  // Without those that have no room.
  void Add(const juce::String& what, const Notes& notes, engine::Tick by);
  void Sound(std::optional<int> key);
  void Point();  // Shows what the mouse would do where it is.
  void Look(double left, int down);
  void LookAtChosen();
  void paint(juce::Graphics& g) override;
  void resized() override;

  Session& session_;
  Transport& transport_;
  std::optional<Spot> spot_;
  size_t index_ = 0, places_ = 0;  // Which place it is, and of how many.
  bool opens_ = false;             // Nothing has been clicked since.
  bool menu_ = false;              // One was open a moment ago.
  int song_ = 0;                   // The one that it is in, by Session::songs.
  Ruler ruler_{kPiano};
  int down_ = 0;  // How many pixels of the keys are above the top.
  engine::Tick grid_ = engine::kTicksPerBeat / 4;
  bool pencil_ = false;
  juce::Point<int> mouse_;  // Where it was last.
  Notes chosen_;
  // What the chosen ones were before the last move, to choose again after Undo, and what they
  // became.
  Notes were_, became_;
  // The last nudge: the notes after it, and those of them that it put others like them on.
  struct {
    std::vector<engine::Note> notes;
    Notes chosen, under;
    int group = 0;
  } nudged_;
  Notes copied_;  // From the line of the grid that the first was nearest to.

  Drag drag_ = Drag::kNone;
  bool dragged_ = false;  // Further than a click may.
  bool copies_ = false;   // It leaves those that it moves where they are.
  bool alt_ = false;      // Down for that, and not to leave the grid, until it is up.
  double pressed_ = 0;    // The tick where the mouse went down, and the key.
  int pressed_key_ = 0;
  engine::Note note_;     // What is drawn, or what it went down on.
  engine::Tick end_ = 0;  // How far a note may stretch.
  engine::Tick by_ = 0;   // How far the chosen ones move or stretch.
  int keys_ = 0;
  double around_ = 0;  // Where the mouse is now, as above.
  int around_key_ = 0;
  std::optional<int> sounding_;

  juce::String step_, words_;  // As shown.
  TrackSlots slots_;           // Of the track, as the roll is over where they are.
  audio::Key back_, cursor_key_, pencil_key_, grid_key_, quantize_;
  juce::Rectangle<int> where_;
  const juce::MouseCursor writes_;  // The pencil, where it would draw.
  std::unique_ptr<Canvas> canvas_;
  Line line_;
};

}  // namespace studio

#endif
