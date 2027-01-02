#include "domains/media/apps/studio/roll.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <iterator>
#include <ranges>
#include <utility>
#include <vector>

#include "domains/media/apps/studio/controls.h"

namespace studio {
namespace {

namespace look = audio::look;
using engine::Note;
using engine::Tick;
using look::kGrid;

constexpr Tick kBeat = engine::kTicksPerBeat;
constexpr int kKeyboard = 128 * Roll::kKey;
constexpr int kMiddleC = 60;
constexpr int kSlots = 20 * kGrid;

void Arrow(juce::Path& path, juce::Rectangle<float> area) {
  const auto at = [&](float x, float y) { return area.getRelativePoint(x, y); };
  path.startNewSubPath(at(0.15f, 0.0f));
  for (const auto& each : {at(0.15f, 0.9f), at(0.37f, 0.69f), at(0.52f, 1.0f), at(0.68f, 0.92f),
                           at(0.54f, 0.62f), at(0.85f, 0.62f)})
    path.lineTo(each);
  path.closeSubPath();
}

// Its tip is at the bottom left.
void Pencil(juce::Path& path, juce::Rectangle<float> area) {
  const auto at = [&](float x, float y) { return area.getRelativePoint(x, y); };
  path.startNewSubPath(at(0.0f, 1.0f));
  for (const auto& each : {at(0.08f, 0.68f), at(0.74f, 0.02f), at(0.98f, 0.26f), at(0.32f, 0.92f)})
    path.lineTo(each);
  path.closeSubPath();
  path.startNewSubPath(at(0.58f, 0.18f));
  path.lineTo(at(0.82f, 0.42f));
}

juce::MouseCursor PencilCursor() {
  constexpr int kSize = 18, kScale = 2;
  juce::Image image(juce::Image::ARGB, kSize * kScale, kSize * kScale, true);
  juce::Graphics g(image);
  g.addTransform(juce::AffineTransform::scale(kScale));
  juce::Path path;
  const auto area = juce::Rectangle<float>(kSize, kSize).reduced(2);
  Pencil(path, area);
  // To be seen over anything.
  g.setColour(juce::Colours::black);
  g.strokePath(path, juce::PathStrokeType(3.5f, juce::PathStrokeType::curved));
  g.fillPath(path);
  g.setColour(juce::Colours::white);
  g.strokePath(path, juce::PathStrokeType(1.25f, juce::PathStrokeType::curved));
  return {juce::ScaledImage(image, kScale), area.getBottomLeft().roundToInt()};
}

struct Grid {
  const char* name;
  Tick step;
};
constexpr std::array<Grid, 6> kGrids{{{"1/4", kBeat},
                                      {"1/8", kBeat / 2},
                                      {"1/8T", kBeat / 3},
                                      {"1/16", kBeat / 4},
                                      {"1/16T", kBeat / 6},
                                      {"1/32", kBeat / 8}}};

Tick LastStart(const Roll::Notes& notes) { return notes.rbegin()->start; }
Tick LastEnd(const Roll::Notes& notes) {
  const auto end = [](const Note& note) { return note.start + note.length; };
  return end(*std::ranges::max_element(notes, {}, end));
}

// Whether the clip there can grow with what is written past its end. Not if anything repeats it, as
// each turn would come later.
bool CanGrow(const project::Track& track, const project::Place& place) {
  const auto clip = std::ranges::find(track.clips, place.clip, &project::Clip::id);
  return clip != track.clips.end() && place.length == clip->length &&
         std::ranges::none_of(track.places, [&](const auto& each) {
           return each.clip == place.clip && each.offset + each.length > clip->length;
         });
}

}  // namespace

// All but the line and the header, kept as a picture so that moving the line over it is quick.
class Roll::Canvas final : public juce::Component {
 public:
  explicit Canvas(Roll& roll) : roll_(roll) {
    setInterceptsMouseClicks(false, false);
    setBufferedToImage(true);
  }

 private:
  void paint(juce::Graphics& g) override {
    const auto* const clip = roll_.ClipOf();
    if (clip == nullptr) return;
    const auto& theme = look::ThemeOf(*this);
    const auto meters = roll_.Meters();
    g.setFont(look::Type(look::kSmall));
    const auto body = getLocalBounds().withTrimmedLeft(kPiano);
    {
      const juce::Graphics::ScopedSaveState saved(g);
      g.reduceClipRegion(body.withTop(kTop));
      g.setColour(theme.edge.withAlpha(0.45f));
      for (int key = 0; key < 128; ++key)
        if (juce::MidiMessage::isMidiNoteBlack(key)) g.fillRect(RowOf(key, body));
      DrawGrid(g, theme, meters, roll_.ruler_, body, roll_.grid_);
      DrawGrid(g, theme, meters, roll_.ruler_, body);  // So the beats stand out.
      DrawNotes(g, theme, *clip);
      g.setColour(theme.edge.withAlpha(0.5f));
      g.fillRect(body.withLeft(std::max(roll_.XOf(clip->length), kPiano)));
      ShadeUnheard(g, *clip);
      if (roll_.drag_ == Drag::kAround) DrawAround(g, theme);
      if (clip->notes->empty() && roll_.drag_ != Drag::kDraw) {
        g.setColour(theme.ink);
        // In the middle of what is seen of the clip, if that has room.
        const int start = std::max(roll_.XOf(0), kPiano);
        const int width = std::min(roll_.XOf(clip->length), getWidth()) - start;
        g.drawText(roll_.pencil_ ? "Click to add a note" : "Double-click to add a note", start,
                   kTop, std::max(width, 24 * audio::look::kGrid), getHeight() - kTop,
                   juce::Justification::centred, false);
      }
    }
    {
      const juce::Graphics::ScopedSaveState saved(g);
      const auto ruler = body.withTop(kHeader).withHeight(Ruler::kHeight);
      g.reduceClipRegion(ruler);
      DrawNumbers(g, theme, meters, roll_.ruler_, ruler);
    }
    g.reduceClipRegion(getLocalBounds().withTop(kTop).withWidth(kPiano));
    DrawPiano(g, theme);
  }

  juce::Rectangle<int> RowOf(int key, juce::Rectangle<int> across) const {
    return across.withY(roll_.YOf(key)).withHeight(kKey);
  }

  void ShadeUnheard(juce::Graphics& g, const project::Clip& clip) {
    const auto& place = roll_.spot_->place;
    if (place.length >= clip.length) return;
    const auto shade = [&](engine::Tick from, engine::Tick until) {
      const int x = roll_.XOf(from);
      g.fillRect(x, kTop, roll_.XOf(until) - x, getHeight() - kTop);
    };
    const auto end = place.offset + place.length;
    if (end > clip.length) return shade(end - clip.length, place.offset);  // As it goes round.
    shade(0, place.offset);
    shade(end, clip.length);
  }

  void DrawPiano(juce::Graphics& g, const look::Theme& theme) {
    const auto keys = getLocalBounds().withWidth(kPiano);
    for (int key = 0; key < 128; ++key) {
      const auto row = RowOf(key, keys);
      g.setColour(juce::MidiMessage::isMidiNoteBlack(key) ? theme.edge : theme.ink);
      g.fillRect(row.withTrimmedBottom(1));
    }
    g.setColour(theme.name);
    g.setFont(look::Type(kKey - 1.0f));
    for (int key = 0; key < 128; key += 12)
      g.drawText(juce::MidiMessage::getMidiNoteName(key, true, true, 4),
                 RowOf(key, keys).withTrimmedRight(kGrid / 2), juce::Justification::centredRight,
                 false);
  }

  void DrawNotes(juce::Graphics& g, const look::Theme& theme, const project::Clip& clip) {
    const auto& tracks = roll_.session_.song().tracks;
    const auto its = std::ranges::find(tracks, roll_.spot_->track, &project::Track::id);
    const auto fill = ColourOf(theme, static_cast<size_t>(its - tracks.begin()));
    const auto draw = [&](const Note& note, bool picked) {
      const int x = roll_.XOf(note.start), end = roll_.XOf(note.start + note.length);
      const auto area = RowOf(note.key, {x, 0, std::max(end - x - 1, 2), 0}).withTrimmedBottom(1);
      if (!g.clipRegionIntersects(area)) return;
      g.setColour(picked ? theme.blue : fill);
      g.fillRoundedRectangle(area.toFloat(), 1.5f);
      if (!picked) return;
      // With an edge, as some tracks are about as pale as the ink.
      g.setColour(theme.ink);
      g.fillRect(area.reduced(1));
    };
    Notes around;
    if (roll_.drag_ == Drag::kAround) around = roll_.Around();
    const auto& chosen = roll_.drag_ == Drag::kAround ? around : roll_.chosen_;
    // Those that are chosen are drawn where they are dragged to.
    const bool copies = roll_.drag_ == Drag::kMove && roll_.copies_;
    for (const auto& note : *clip.notes) {
      if (roll_.XOf(note.start) > getWidth()) break;
      if (note.start < clip.length && (copies || !chosen.contains(note))) draw(note, false);
    }
    for (const auto& note : chosen) draw(roll_.Dragged(note), true);
    if (roll_.drag_ == Drag::kDraw) draw(roll_.note_, true);
  }

  void DrawAround(juce::Graphics& g, const look::Theme& theme) {
    const auto [left, right] =
        std::minmax({roll_.ruler_.XOf(roll_.pressed_), roll_.ruler_.XOf(roll_.around_)});
    const auto [low, high] = std::minmax(roll_.pressed_key_, roll_.around_key_);
    g.setColour(theme.ink);
    g.drawRect(juce::Rectangle<int>::leftTopRightBottom(left, roll_.YOf(high), right + 1,
                                                        roll_.YOf(low) + kKey));
  }

  Roll& roll_;
};

Roll::Roll(Session& session, Transport& transport)
    : session_(session),
      transport_(transport),
      slots_(
          session, [this] { return spot_ ? spot_->track : 0; }, [] {}, show),
      back_("back", "Close", audio::Words("Close"), [this] { Close(); }),
      cursor_key_("cursor", "Cursor", Drawn(Arrow), [this] { SetPencil(false); }),
      pencil_key_("pencil", "Pencil", Drawn(Pencil, kLine), [this] { SetPencil(true); }),
      grid_key_("grid", "Grid", audio::Showing(step_),
                [this] {
                  Grids().showMenuAsync(juce::PopupMenu::Options().withTargetComponent(grid_key_));
                }),
      quantize_("quantize", "Quantize", audio::Words("Quantize"), [this] { Quantize(); }),
      writes_(PencilCursor()),
      canvas_(std::make_unique<Canvas>(*this)) {
  setComponentID("roll");
  setTitle("Piano Roll");
  setOpaque(true);
  line_.setComponentID("line");
  addAndMakeVisible(*canvas_);
  addChildComponent(line_);
  for (juce::Component* const each :
       std::initializer_list<juce::Component*>{&slots_.instrument, &slots_.effects, &back_,
                                               &cursor_key_, &pencil_key_, &grid_key_, &quantize_})
    addAndMakeVisible(*each);
  for (auto* const each : {&cursor_key_, &pencil_key_}) {
    each->setToggleable(true);
    each->setTooltip(each->getName() + " (B)");
  }
  cursor_key_.setConnectedEdges(juce::Button::ConnectedOnRight);
  pencil_key_.setConnectedEdges(juce::Button::ConnectedOnLeft);
  SetPencil(false);
  grid_key_.setConnectedEdges(juce::Button::ConnectedOnRight);
  quantize_.setConnectedEdges(juce::Button::ConnectedOnLeft);
  setVisible(false);
  Refresh();
}

Roll::~Roll() = default;

const project::Track* Roll::TrackOf() const {
  return spot_ ? project::Find(session_.song(), spot_->track) : nullptr;
}

const project::Clip* Roll::ClipOf() const {
  const auto* const track = TrackOf();
  if (track == nullptr) return nullptr;
  const auto clip = std::ranges::find(track->clips, spot_->place.clip, &project::Clip::id);
  return clip == track->clips.end() ? nullptr : &*clip;
}

Tick Roll::End() const {
  return CanGrow(*TrackOf(), spot_->place) ? project::kLongest : ClipOf()->length;
}

Tick Roll::LastStep() const {
  const auto last = static_cast<double>(First() + ClipOf()->length - 1);
  return std::max(SnapBack(Meters(), last, grid_) - First(), engine::Tick{0});
}

void Roll::Open(const Spot& spot) {
  Close();
  spot_ = spot;
  song_ = session_.songs();
  places_ = 0;
  opens_ = true;
  session_.Select(spot.track);
  Refresh();
  const auto* const clip = ClipOf();
  if (clip == nullptr) return;
  const auto meters = Meters();
  // Some room to write on, if it can be.
  const auto end = End() > clip->length ? meters.BarAt(First() + clip->length).end : 0;
  const auto shown = std::max(end - First(), clip->length);
  ruler_.zoom =
      std::clamp((getWidth() - kPiano) * static_cast<double>(kBeat) / static_cast<double>(shown),
                 kFarthest, kNearest);
  int low = kMiddleC, high = kMiddleC;
  if (!clip->notes->empty()) {
    const auto [least, most] =
        std::ranges::minmax(*clip->notes | std::views::transform(&Note::key));
    low = least;
    high = most;
  }
  const int middle = (127 - high + 128 - low) * kKey / 2;
  Look(static_cast<double>(First()), middle - (getHeight() - kTop) / 2);
}

void Roll::Close() {
  Sound({});
  drag_ = Drag::kNone;
  chosen_.clear();
  were_.clear();
  became_.clear();
  nudged_ = {};
  spot_ = {};
  setVisible(false);
}

void Roll::Refresh() {
  const auto was = First();
  if (!spot_) return;
  const auto* const track = TrackOf();
  if (track == nullptr || track->id != session_.track() || song_ != session_.songs() ||
      transport_.recording())
    return Close();
  // An edit that changes a place leaves them in order.
  const auto& places = track->places;
  if (const auto found = std::ranges::find(places, spot_->place); found != places.end())
    index_ = static_cast<size_t>(found - places.begin());
  else if (places.size() == places_ && index_ < places.size())
    spot_->place = places[index_];
  else
    return Close();
  places_ = places.size();
  const auto* const clip = ClipOf();
  if (clip == nullptr) return;
  setVisible(true);
  if (!chosen_.empty()) {
    const Notes written(clip->notes->begin(), clip->notes->end());
    const auto gone = [&](const auto& note) { return !written.contains(note); };
    if (chosen_ == became_ && std::ranges::any_of(chosen_, gone)) chosen_ = were_;
    std::erase_if(chosen_, gone);
  }
  if ((drag_ == Drag::kMove || drag_ == Drag::kStretch) && !chosen_.contains(note_))
    drag_ = Drag::kNone;
  slots_.Refresh();
  words_ = track->name;
  if (const auto others = std::ranges::count(places, clip->id, &project::Place::clip) - 1;
      others > 0)
    words_ << ". Linked to " << static_cast<int>(others) << " other clip"
           << (others > 1 ? "s" : "");
  step_ = juce::String("Grid ") + std::ranges::find(kGrids, grid_, &Grid::step)->name;
  grid_key_.repaint();
  repaint(where_);
  Look(ruler_.left + static_cast<double>(First() - was), down_);
}

void Roll::Tick() {
  menu_ = getCurrentlyModalComponent() != nullptr;
  const auto* const clip = ClipOf();
  if (clip == nullptr) return;
  const auto at = Playing();
  const int x = ruler_.XOf(static_cast<double>(First()) + at.value_or(0));
  line_.setVisible(at && x >= kPiano && x < getWidth());
  line_.setBounds(x, kHeader, Line::kWidth, getHeight() - kHeader);
}

void Roll::Look(double left, int down) {
  const auto* const clip = ClipOf();
  const auto first = static_cast<double>(First());
  ruler_.left = std::clamp(left, first, first + (clip ? static_cast<double>(clip->length) : 0.0));
  down_ = std::clamp(down, 0, std::max(0, kKeyboard + kTop - getHeight()));
  canvas_->repaint();
}

// As far as it takes. Those that don't fit are left alone, unless none can be seen.
void Roll::LookAtChosen() {
  if (chosen_.empty()) return;
  const auto by = [](int from, int until, int least, int most) {
    if (until - from > most - least) return from < most && until > least ? 0 : from - least;
    return std::min(from - least, 0) + std::max(until - most, 0);
  };
  const auto [low, high] = std::ranges::minmax(chosen_ | std::views::transform(&Note::key));
  const int along = by(XOf(chosen_.begin()->start), XOf(LastEnd(chosen_)), kPiano, getWidth());
  const int down = by(YOf(high), YOf(low) + kKey, kTop, getHeight());
  Look(ruler_.left + along / ruler_.PerTick(), down_ + down);
}

void Roll::Zoom(double by) {
  ruler_.ZoomAround((kPiano + getWidth()) / 2, by, kFarthest, kNearest);
  Look(ruler_.left, down_);
}

int Roll::KeyAt(int y) const { return std::clamp(127 - (y - kTop + down_) / kKey, 0, 127); }

Tick Roll::SnapTo(double tick, bool free) const {
  const auto to = free ? std::llround(tick) : Snap(Meters(), tick, grid_);
  return std::max(engine::Tick{to} - First(), engine::Tick{0});
}

Tick Roll::LineAt(engine::Tick tick) const {
  return SnapTo(static_cast<double>(First() + tick), false);
}

bool Roll::GoesRound() const {
  const auto length = ClipOf()->length;
  return spot_->place.length > length ||
         project::LoopOf(session_.song()) == engine::Loop{First(), First() + length};
}

Tick Roll::MostRight() const {
  return End() > ClipOf()->length ? project::kLongest
                                  : std::max(LastStep() - LastStart(chosen_), engine::Tick{0});
}

std::optional<double> Roll::Playing() const {
  const auto& place = spot_->place;
  const double at = transport_.position();
  const auto start = static_cast<double>(place.start);
  if (at < start || at >= start + static_cast<double>(place.length)) return {};
  return std::fmod(at - static_cast<double>(First()), static_cast<double>(ClipOf()->length));
}

std::optional<Note> Roll::NoteAt(juce::Point<int> at) const {
  const auto* const clip = ClipOf();
  if (clip == nullptr || at.x < kPiano || at.y < kTop) return {};
  const auto& notes = *clip->notes;
  // The last is on top.
  const auto note = std::find_if(notes.rbegin(), notes.rend(), [&](const auto& each) {
    return each.key == KeyAt(at.y) && each.start < clip->length && at.x >= XOf(each.start) &&
           at.x < std::max(XOf(each.start + each.length), XOf(each.start) + 2);
  });
  return note == notes.rend() ? std::nullopt : std::optional(*note);
}

bool Roll::OnEdge(const Note& note, int x) const {
  return studio::OnEdge(x, XOf(note.start), XOf(note.start + note.length));
}

Roll::Notes Roll::Around() const {
  const auto [from, until] = std::minmax(pressed_, around_);
  const auto [low, high] = std::minmax(pressed_key_, around_key_);
  auto all = chosen_;
  const auto* const clip = ClipOf();
  for (const auto& note : *clip->notes) {
    const auto start = static_cast<double>(First() + note.start);
    if (note.start < clip->length && note.key >= low && note.key <= high && start < until &&
        start + static_cast<double>(note.length) > from)
      all.insert(note);
  }
  return all;
}

Note Roll::Dragged(Note note) const {
  if (drag_ == Drag::kMove) {
    note.start += by_;
    note.key = static_cast<std::uint8_t>(note.key + keys_);
  } else if (drag_ == Drag::kStretch && by_ != 0) {
    note.length = std::max(std::min(note.length + by_, end_ - note.start), kShortest);
  }
  return note;
}

void Roll::mouseDown(const juce::MouseEvent& event) {
  drag_ = Drag::kNone;
  dragged_ = copies_ = alt_ = false;
  by_ = 0;
  keys_ = 0;
  const auto at = event.getPosition();
  const auto* const clip = ClipOf();
  // The click that closes a menu is only for that, and what opened this may go on.
  if (clip == nullptr || at.y < kHeader || menu_) return;
  if (event.mods.isPopupMenu()) {
    if (at.x >= kPiano && at.y >= kTop) show(MenuAt(at), nullptr);
    return;
  }
  if (opens_ && event.getNumberOfClicks() > 1) return;
  opens_ = false;
  pressed_ = around_ = ruler_.TickAt(at.x);
  pressed_key_ = around_key_ = KeyAt(at.y);
  if (at.y < kTop) {
    if (at.x >= kPiano) drag_ = Drag::kGoTo;
  } else if (at.x < kPiano) {
    drag_ = Drag::kKeys;
    Sound(pressed_key_);
  } else if (const auto note = NoteAt(at)) {
    if (event.mods.isShiftDown() && chosen_.erase(*note) > 0) return canvas_->repaint();
    if (!event.mods.isShiftDown() && !chosen_.contains(*note)) chosen_.clear();
    chosen_.insert(*note);
    note_ = *note;
    end_ = End();
    drag_ = OnEdge(note_, at.x) ? Drag::kStretch : Drag::kMove;
    // Ctrl too, as many desktops on Linux keep Alt for their windows. On a Mac it is a right-click.
    alt_ = drag_ == Drag::kMove && event.mods.isAltDown();
    copies_ = alt_ || (drag_ == Drag::kMove && event.mods.isCtrlDown());
    Sound(note_.key);
  } else if (pencil_ ? !event.mods.isShiftDown()
                     : event.getNumberOfClicks() % 2 == 0) {  // The next of a fast few is 4.
    Draw(at, event.mods.isAltDown());
    if (drag_ == Drag::kDraw) Sound(note_.key);
  } else {
    if (!event.mods.isShiftDown()) chosen_.clear();
    drag_ = Drag::kAround;
  }
  canvas_->repaint();
}

void Roll::Draw(juce::Point<int> at, bool free) {
  chosen_.clear();
  const double tick = ruler_.TickAt(at.x);
  const auto start = free ? SnapTo(tick, true)
                          : std::max(SnapBack(Meters(), tick, grid_) - First(), engine::Tick{0});
  if (start >= End()) return;
  note_ = {start, std::min(grid_, End() - start), static_cast<std::uint8_t>(KeyAt(at.y))};
  drag_ = Drag::kDraw;
}

void Roll::mouseDrag(const juce::MouseEvent& event) {
  if (drag_ == Drag::kNone || (!dragged_ && event.getDistanceFromDragStart() < kShake)) return;
  dragged_ = true;
  // None that is out of sight is chosen.
  const auto seen = getLocalBounds().withTop(kTop).withLeft(kPiano).withTrimmedBottom(1);
  const auto at =
      drag_ == Drag::kAround ? seen.getConstrainedPoint(event.getPosition()) : event.getPosition();
  around_ = ruler_.TickAt(at.x);
  around_key_ = KeyAt(at.y);
  const double moved = around_ - pressed_;
  // Dragged straight up or down, a note that is off the grid stays there.
  const bool along = std::abs(moved) * ruler_.PerTick() >= kShake;
  alt_ = alt_ && event.mods.isAltDown();
  const bool free = event.mods.isAltDown() && !alt_;
  const auto shortest = free ? kShortest : grid_;
  const auto from = static_cast<double>(First() + note_.start);
  if (drag_ == Drag::kMove) {
    const auto [low, high] = std::ranges::minmax(chosen_ | std::views::transform(&Note::key));
    keys_ = std::clamp(around_key_ - pressed_key_, -int{low}, 127 - high);
    by_ = along ? std::clamp(SnapTo(from + moved, free) - note_.start, -chosen_.begin()->start,
                             MostRight())
                : 0;
    Sound(note_.key + keys_);
  } else if (drag_ == Drag::kStretch) {
    const auto end = SnapTo(from + static_cast<double>(note_.length) + moved, free);
    by_ = along ? std::max(end - note_.start, shortest) - note_.length : 0;
  } else if (drag_ == Drag::kDraw) {
    note_.length =
        std::min(std::max(SnapTo(around_, free) - note_.start, shortest), End() - note_.start);
  } else if (drag_ == Drag::kKeys) {
    return Sound(around_key_);
  } else if (drag_ == Drag::kGoTo) {
    return;
  }
  canvas_->repaint();
}

void Roll::mouseUp(const juce::MouseEvent& event) {
  Sound({});
  if (drag_ == Drag::kGoTo)
    transport_.GoTo(std::max(Snap(Meters(), ruler_.TickAt(event.x)), engine::Tick{0}));
  Finish(event.mods.isShiftDown());
}

void Roll::Finish(bool adds) {
  Notes come;
  if (drag_ == Drag::kAround)
    come = Around();
  else if (drag_ == Drag::kMove || drag_ == Drag::kStretch)
    std::ranges::transform(chosen_, std::inserter(come, come.end()),
                           [this](const auto& note) { return Dragged(note); });
  const auto drag = std::exchange(drag_, Drag::kNone);
  switch (drag) {
    case Drag::kMove:
    case Drag::kStretch:
      if (!dragged_)
        chosen_ = adds ? chosen_ : Notes{note_};
      else if (copies_)
        Replace("Copy Notes", {}, come, LastStart(come) + 1);
      else if (drag == Drag::kMove)
        Replace("Move Notes", Notes(chosen_), come, LastStart(come) + 1);
      else
        Replace("Resize Notes", Notes(chosen_), come, LastEnd(come));
      break;
    case Drag::kDraw:
      Replace("Add Note", {}, {note_}, note_.start + note_.length);
      break;
    case Drag::kAround:
      chosen_ = come;
      break;
    case Drag::kGoTo:
      Tick();
      break;
    case Drag::kKeys:
    case Drag::kNone:
      break;
  }
  canvas_->repaint();
}

void Roll::Replace(const juce::String& what, const Notes& gone, const Notes& come,
                   engine::Tick reach, int group) {
  if (gone == come || session_.waits()) return;  // The notes may be about to change.
  const auto spot = *spot_;
  if (group == 0 || group != nudged_.group) were_ = gone;
  chosen_ = became_ = come;
  session_.Edit(
      what,
      [spot, gone, come, reach](auto& song) {
        auto* const track = project::Find(song, spot.track);
        if (track == nullptr) return;
        const auto clip = std::ranges::find(track->clips, spot.place.clip, &project::Clip::id);
        const auto place = std::ranges::find(track->places, spot.place);
        if (clip == track->clips.end() || place == track->places.end()) return;
        auto notes = *clip->notes;
        std::erase_if(notes, [&](const auto& note) { return gone.contains(note); });
        // Two that are the same sound like one.
        auto fresh = come;
        for (const auto& note : notes) fresh.erase(note);
        notes.insert(notes.end(), fresh.begin(), fresh.end());
        std::ranges::stable_sort(notes, {}, &Note::start);
        clip->notes = std::move(notes);
        if (reach <= clip->length || !CanGrow(*track, *place)) return;
        const engine::MeterMap meters(song.meters);
        clip->length = place->length = meters.BarAt(place->start + reach - 1).end - place->start;
      },
      group);
}

bool Roll::empty() const {
  const auto* const clip = ClipOf();
  return clip == nullptr || std::ranges::none_of(*clip->notes, [&](const auto& note) {
           return note.start < clip->length;
         });
}

void Roll::ChooseAll() {
  const auto* const clip = ClipOf();
  if (clip == nullptr || drag_ != Drag::kNone) return;
  chosen_ = {clip->notes->begin(), clip->notes->end()};
  std::erase_if(chosen_, [&](const auto& note) { return note.start >= clip->length; });
  canvas_->repaint();
}

void Roll::Delete() {
  if (!chosen_.empty() && drag_ == Drag::kNone) Replace("Delete Notes", Notes(chosen_), {}, 0);
}

void Roll::ChooseNone() {
  if (drag_ != Drag::kNone) return;
  chosen_.clear();
  canvas_->repaint();
}

void Roll::Copy() {
  if (chosen_.empty() || drag_ != Drag::kNone) return;
  copied_.clear();
  const auto from = LineAt(chosen_.begin()->start);
  for (auto note : chosen_) {
    note.start -= from;
    copied_.insert(note);
  }
}

void Roll::Cut() {
  if (chosen_.empty() || drag_ != Drag::kNone) return;
  Copy();
  Replace("Cut Notes", Notes(chosen_), {}, 0);
}

void Roll::Paste() {
  if (!can_paste() || drag_ != Drag::kNone) return;
  const auto playing = Playing();
  const auto at = playing ? LineAt(std::llround(*playing)) : spot_->place.offset;
  Add("Paste Notes", copied_, at >= ClipOf()->length && GoesRound() ? 0 : at);
}

void Roll::Duplicate() {
  if (chosen_.empty() || drag_ != Drag::kNone) return;
  // After the last of them, however short that is.
  const auto end = std::max(LineAt(LastEnd(chosen_)), LineAt(LastStart(chosen_)) + grid_);
  Add("Duplicate Notes", chosen_, end - LineAt(chosen_.begin()->start));
}

void Roll::Add(const juce::String& what, const Notes& notes, engine::Tick by) {
  by = std::max(by, -notes.begin()->start);
  const auto end = End();
  Notes come;
  for (auto note : notes) {
    note.start += by;
    if (note.start < end) come.insert(note);
  }
  if (come.empty()) return;
  Replace(what, {}, come, LastStart(come) + 1);
  LookAtChosen();
}

void Roll::Nudge(int steps, int keys) {
  if (chosen_.empty() || drag_ != Drag::kNone || session_.waits()) return;
  const auto [low, high] = std::ranges::minmax(chosen_ | std::views::transform(&Note::key));
  if (low + keys < 0 || high + keys > 127) return;
  const auto by = std::clamp(steps * grid_, -chosen_.begin()->start, MostRight());
  if (by == 0 && keys == 0) return;
  Notes come;
  for (auto note : chosen_) {
    note.start += by;
    note.key = static_cast<std::uint8_t>(note.key + keys);
    come.insert(note);
  }
  const bool again = nudged_.chosen == chosen_ && nudged_.notes == *ClipOf()->notes;
  if (!again) nudged_ = {};
  Notes others(ClipOf()->notes->begin(), ClipOf()->notes->end());
  for (const auto& note : chosen_) others.erase(note);
  others.insert(nudged_.under.begin(), nudged_.under.end());
  auto all = come;
  all.insert(nudged_.under.begin(), nudged_.under.end());
  const int group = again ? nudged_.group : session_.NewGroup();
  Replace("Move Notes", Notes(chosen_), all, LastStart(come) + 1, group);
  chosen_ = became_ = come;
  std::erase_if(others, [&](const auto& note) { return !come.contains(note); });
  nudged_ = {*ClipOf()->notes, come, others, group};
  LookAtChosen();
}

juce::PopupMenu Roll::MenuAt(juce::Point<int> at) {
  juce::PopupMenu menu;
  if (ClipOf() == nullptr) return menu;
  if (const auto note = NoteAt(at)) {
    if (!chosen_.contains(*note)) chosen_ = {*note};
    canvas_->repaint();
  } else {
    menu.addItem("Add Note", TickAt(at.x) < static_cast<double>(End()), false, [this, at] {
      if (ClipOf() == nullptr) return;
      Draw(at, false);
      Finish(false);
    });
    menu.addSeparator();
  }
  const bool some = !chosen_.empty(), any = !empty();
  menu.addItem("Cut", some, false, [this] { Cut(); });
  menu.addItem("Copy", some, false, [this] { Copy(); });
  menu.addItem("Paste", can_paste(), false, [this] { Paste(); });
  menu.addItem("Duplicate", some, false, [this] { Duplicate(); });
  menu.addItem("Delete", some, false, [this] { Delete(); });
  menu.addSeparator();
  menu.addItem("Select All", any, false, [this] { ChooseAll(); });
  menu.addItem("Select None", some, false, [this] { ChooseNone(); });
  menu.addItem("Quantize", any, false, [this] { Quantize(); });
  return menu;
}

void Roll::Quantize() {
  if (empty() || drag_ != Drag::kNone) return;
  const bool all = chosen_.empty();
  if (all) ChooseAll();
  const auto meters = Meters();
  const auto length = ClipOf()->length;
  const bool round = GoesRound();
  Notes come;
  for (auto note : chosen_) {
    const auto to = Snap(meters, static_cast<double>(First() + note.start), grid_) - First();
    if (to < length)
      note.start = std::max(to, engine::Tick{0});
    else if (round)
      note.start = 0;
    come.insert(note);
  }
  Replace("Quantize Notes", Notes(chosen_), come, 0);
  if (all) chosen_.clear();
}

juce::PopupMenu Roll::Grids() {
  juce::PopupMenu menu;
  for (const auto& each : kGrids)
    menu.addItem(each.name, true, each.step == grid_, [this, step = each.step] {
      grid_ = step;
      Refresh();
    });
  return menu;
}

void Roll::Sound(std::optional<int> key) {
  if (key == sounding_) return;
  if (sounding_) session_.Play(juce::MidiMessage::noteOff(kChannel, *sounding_));
  sounding_ = key;
  if (key) session_.Play(juce::MidiMessage::noteOn(kChannel, *key, Note{}.velocity));
}

void Roll::SetPencil(bool pencil) {
  pencil_ = pencil;
  cursor_key_.setToggleState(!pencil, juce::dontSendNotification);
  pencil_key_.setToggleState(pencil, juce::dontSendNotification);
  Point();
  canvas_->repaint();
}

void Roll::mouseMove(const juce::MouseEvent& event) {
  mouse_ = event.getPosition();
  Point();
}

void Roll::Point() {
  const auto note = NoteAt(mouse_);
  const bool draws = ClipOf() != nullptr && pencil_ && !note && mouse_.x >= kPiano &&
                     mouse_.y >= kTop && TickAt(mouse_.x) < static_cast<double>(End());
  if (draws)
    setMouseCursor(writes_);
  else
    setMouseCursor(note && OnEdge(*note, mouse_.x) ? juce::MouseCursor::LeftRightResizeCursor
                                                   : juce::MouseCursor::NormalCursor);
}

void Roll::mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel) {
  const auto turn = TurnOf(event, wheel);
  ruler_.ZoomAround(event.x, turn.zoom, kFarthest, kNearest);
  Look(ruler_.left + turn.along / ruler_.PerTick(), down_ + turn.down);
}

void Roll::mouseMagnify(const juce::MouseEvent& event, float by) {
  ruler_.ZoomAround(event.x, by, kFarthest, kNearest);
  Look(ruler_.left, down_);
}

void Roll::paint(juce::Graphics& g) {
  const auto& theme = look::ThemeOf(*this);
  g.fillAll(theme.well);
  g.setFont(look::Type(look::kSmall));
  audio::DrawText(g, theme, words_, theme.ink, where_, juce::Justification::centredLeft);
}

void Roll::resized() {
  canvas_->setBounds(getLocalBounds());
  auto header = getLocalBounds().removeFromTop(kHeader).reduced(kGrid / 2, kGrid / 2);
  back_.setBounds(header.removeFromLeft(8 * kGrid));
  header.removeFromLeft(kGrid);
  quantize_.setBounds(header.removeFromRight(9 * kGrid));
  grid_key_.setBounds(header.removeFromRight(10 * kGrid));
  header.removeFromRight(kGrid);
  pencil_key_.setBounds(header.removeFromRight(4 * kGrid));
  cursor_key_.setBounds(header.removeFromRight(4 * kGrid));
  header.removeFromRight(kGrid);
  slots_.Place(header.removeFromRight(kSlots).withSizeKeepingCentre(kSlots, 2 * kGrid));
  header.removeFromRight(kGrid);
  where_ = header;
  Look(ruler_.left, down_);
}

}  // namespace studio
