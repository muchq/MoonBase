#include "domains/media/apps/studio/arrangement.h"

#include <algorithm>
#include <cmath>

namespace studio {
namespace {

namespace look = audio::look;
using look::kGrid;

constexpr double kWheel = 256;            // Pixels, for all of one turn.
constexpr int kShake = 4;                 // Pixels that a click may move.
constexpr int kFewestPixels = 5 * kGrid;  // From one number on the ruler to the next.

// So that neighbours differ.
juce::Colour ColourOf(const look::Theme& theme, size_t row) {
  return theme.caps[row % theme.caps.size()];
}

double PixelsPerTick(double zoom) { return zoom / static_cast<double>(engine::kTicksPerBeat); }

}  // namespace

// All but the line, kept as a picture so that moving the line over it is quick.
class Arrangement::Canvas final : public juce::Component {
 public:
  explicit Canvas(Arrangement& view) : view_(view) {
    setInterceptsMouseClicks(false, false);
    setOpaque(true);
    setBufferedToImage(true);
  }

 private:
  void paint(juce::Graphics& g) override {
    const auto& theme = look::ThemeOf(*this);
    g.fillAll(theme.well);
    g.setFont(look::Type());
    const auto& song = view_.session_.song();
    const auto body = getLocalBounds().withTrimmedLeft(kHeads);
    {
      const juce::Graphics::ScopedSaveState saved(g);
      g.reduceClipRegion(body.withTrimmedTop(kRuler));
      for (size_t i = 0; i < song.tracks.size(); ++i)
        if (song.tracks[i].id == view_.session_.track()) {
          g.setColour(theme.card.withAlpha(0.5f));
          g.fillRect(RowOf(i));
        }
      DrawGrid(g, theme, song, false);
      for (size_t i = 0; i < song.tracks.size(); ++i)
        DrawClips(g, theme, song.tracks[i], ColourOf(theme, i), RowOf(i));
    }
    {
      const juce::Graphics::ScopedSaveState saved(g);
      g.reduceClipRegion(body.withHeight(kRuler));
      DrawLoop(g, theme, song, body.withHeight(kRuler));
      DrawGrid(g, theme, song, true);
    }
    const juce::Graphics::ScopedSaveState saved(g);
    g.reduceClipRegion(getLocalBounds().withTrimmedTop(kRuler).withWidth(kHeads));
    for (size_t i = 0; i < song.tracks.size(); ++i)
      DrawHead(g, theme, song.tracks[i], ColourOf(theme, i), RowOf(i).withX(0).withWidth(kHeads));
    g.setColour(theme.muted);
    g.drawText("+ Add a track", RowOf(song.tracks.size()).withX(0).withWidth(kHeads).reduced(kGrid),
               juce::Justification::centredLeft, true);
  }

  juce::Rectangle<int> RowOf(size_t index) const {
    return {kHeads, kRuler + static_cast<int>(index) * kRow - view_.down_, getWidth() - kHeads,
            kRow};
  }

  void DrawGrid(juce::Graphics& g, const look::Theme& theme, const project::Project& song,
                bool numbers) {
    const engine::MeterMap meters(song.meters);
    const double last = view_.TickAt(getWidth());
    int drawn = -kFewestPixels;  // Where the last one is.
    for (auto bar = meters.BarAt(static_cast<engine::Tick>(view_.left_));
         static_cast<double>(bar.start) < last; bar = meters.BarAt(bar.end)) {
      const int x = view_.XOf(bar.start);
      const engine::Tick beat = engine::MeterMap::TicksPerBeat(meters.At(bar.start));
      if (numbers) {
        if (x < drawn + kFewestPixels) continue;
        drawn = x;
        g.setColour(theme.muted);
        g.drawText(juce::String(bar.number), x + 3, 0, kFewestPixels, kRuler,
                   juce::Justification::centredLeft, false);
        g.fillRect(x, kRuler / 2, 1, kRuler / 2);
        continue;
      }
      g.setColour(theme.muted.withAlpha(0.35f));
      if (x >= drawn + kGrid) g.fillRect(drawn = x, 0, 1, getHeight());
      g.setColour(theme.muted.withAlpha(0.12f));
      if (PixelsPerTick(view_.zoom_) * static_cast<double>(beat) < kGrid) continue;
      for (engine::Tick at = bar.start + beat; at < bar.end; at += beat)
        g.fillRect(view_.XOf(at), 0, 1, getHeight());
    }
  }

  void DrawLoop(juce::Graphics& g, const look::Theme& theme, const project::Project& song,
                juce::Rectangle<int> ruler) {
    const auto& loop = view_.loop_ ? view_.loop_ : song.loop;
    if (!loop) return;
    const int x = view_.XOf(loop->start);
    g.setColour(theme.blue.withAlpha(view_.loop_ || song.loops ? 0.55f : 0.15f));
    g.fillRect(ruler.withX(x).withRight(view_.XOf(loop->end)));
  }

  void DrawHead(juce::Graphics& g, const look::Theme& theme, const project::Track& track,
                juce::Colour colour, juce::Rectangle<int> area) {
    const bool chosen = track.id == view_.session_.track();
    g.setColour(chosen ? theme.card : theme.card.darker(0.5f));
    g.fillRect(area.withTrimmedBottom(1));
    g.setColour(colour);
    g.fillRect(area.removeFromLeft(kGrid / 2).withTrimmedBottom(1));
    area = area.reduced(kGrid, 2);
    g.setColour(chosen ? theme.ink : theme.muted);
    g.drawText(track.name, area.removeFromTop(area.getHeight() / 2),
               juce::Justification::centredLeft, true);
    const bool off = view_.session_.Trouble(track.id).isNotEmpty();
    const auto name = track.instrument ? track.instrument->name : juce::String("No instrument");
    g.setColour(off ? theme.caps[0].brighter(0.5f) : theme.muted);
    g.drawText(off ? name + " is off" : name, area, juce::Justification::centredLeft, true);
  }

  void DrawClips(juce::Graphics& g, const look::Theme& theme, const project::Track& track,
                 juce::Colour colour, juce::Rectangle<int> row) {
    for (const auto& there : track.places) {
      const bool chosen = view_.chosen_ == Chosen{track.id, there};
      const auto& place = chosen && view_.dragged_ ? *view_.dragged_ : there;
      const auto clip = std::ranges::find(track.clips, place.clip, &project::Clip::id);
      const int x = view_.XOf(place.start);
      const int end = view_.XOf(place.start + place.length);
      const auto area = row.withX(x).withRight(std::max(end, x + 2)).reduced(0, 2);
      if (!g.clipRegionIntersects(area)) continue;
      g.setColour(colour.withAlpha(0.55f));  // So that one under another shows.
      g.fillRoundedRectangle(area.toFloat(), 3.0f);
      const juce::Graphics::ScopedSaveState saved(g);
      g.reduceClipRegion(area);
      DrawNotes(g, theme, *clip, place, area);
      g.setColour(chosen ? theme.ink : colour);
      g.drawRoundedRectangle(area.toFloat().reduced(0.5f), 3.0f, chosen ? 2.0f : 1.0f);
    }
  }

  void DrawNotes(juce::Graphics& g, const look::Theme& theme, const project::Clip& clip,
                 const project::Place& place, juce::Rectangle<int> area) {
    int low = 127, high = 0;
    for (const auto& note : *clip.notes) {
      low = std::min<int>(low, note.key);
      high = std::max<int>(high, note.key);
    }
    // At least an octave, or a tune on one key would fill it.
    const int keys = std::max(high - low + 1, 12);
    const int lowest = low - (keys - (high - low + 1)) / 2;
    const auto inside = area.reduced(0, 3).toFloat();
    const float tall = inside.getHeight() / static_cast<float>(keys);
    const auto visible = g.getClipBounds();
    const double from = std::max(view_.TickAt(visible.getX()), static_cast<double>(place.start));
    const double until = view_.TickAt(visible.getRight());
    const engine::Tick first = place.start - place.offset;
    const auto turn = static_cast<engine::Tick>(from - static_cast<double>(first)) / clip.length;
    for (engine::Tick at = first + turn * clip.length;
         at < place.start + place.length && static_cast<double>(at) < until; at += clip.length) {
      g.setColour(theme.edge.withAlpha(0.5f));
      if (at > place.start) g.fillRect(view_.XOf(at), area.getY(), 1, kRow);
      g.setColour(theme.ink);
      for (const auto& note : *clip.notes) {
        if (note.start >= clip.length || at + note.start < place.start) continue;
        const int x = view_.XOf(at + note.start);
        const auto length = std::min(note.length, clip.length - note.start);
        const int end = view_.XOf(at + note.start + length);
        if (end < visible.getX() || x > visible.getRight()) continue;
        g.fillRect(static_cast<float>(x),
                   inside.getBottom() - static_cast<float>(note.key - lowest + 1) * tall,
                   static_cast<float>(std::max(end - x - 1, 1)), std::max(tall, 1.5f));
      }
    }
  }

  Arrangement& view_;
};

class Arrangement::Line final : public juce::Component {
 public:
  static constexpr int kWidth = 2;

  Line() { setInterceptsMouseClicks(false, false); }
  void Record(bool on) {
    if (std::exchange(records_, on) != on) repaint();
  }

 private:
  void paint(juce::Graphics& g) override {
    const auto& theme = look::ThemeOf(*this);
    g.fillAll(records_ ? theme.caps[0] : theme.ink);
  }

  bool records_ = false;
};

Arrangement::Arrangement(Session& session, Transport& transport)
    : session_(session),
      transport_(transport),
      canvas_(std::make_unique<Canvas>(*this)),
      line_(std::make_unique<Line>()) {
  setComponentID("arrangement");
  setTitle("Song");
  addAndMakeVisible(*canvas_);
  addChildComponent(*line_);
  Refresh();
}

Arrangement::~Arrangement() = default;

void Arrangement::resized() {
  canvas_->setBounds(getLocalBounds());
  Look(left_, down_);
}

void Arrangement::Refresh() {
  const auto& song = session_.song();
  if (chosen_) {
    const auto* const track = project::Find(song, chosen_->track);
    if (track == nullptr || std::ranges::count(track->places, chosen_->place) == 0) chosen_ = {};
  }
  int down = down_;
  if (shown_ != session_.track()) {
    shown_ = session_.track();
    const auto found = std::ranges::find(song.tracks, shown_, &project::Track::id);
    const int row = static_cast<int>(found - song.tracks.begin()) * kRow;
    down = std::clamp(down, std::min(row, row + kRow + kRuler - getHeight()), row);
  }
  Look(left_, down);
  line_->Record(transport_.recording());
}

void Arrangement::Tick() {
  const double at = transport_.position();
  if (!transport_.playing() || InSight(at)) strayed_ = false;
  if (transport_.playing() && !InSight(at) && !strayed_ && !dragged_ && !loop_) {
    const engine::MeterMap meters(session_.song().meters);
    Look(static_cast<double>(meters.BarAt(static_cast<engine::Tick>(at)).start), down_);
    if (!InSight(at)) Look(at, down_);  // As the bar is longer than the view.
  }
  line_->setVisible(InSight(at));
  line_->setBounds(XOf(at), 0, Line::kWidth, getHeight());
}

int Arrangement::XOf(double tick) const {
  // Far away it is only somewhere out of sight.
  constexpr double kFar = 1e6;
  return kHeads + static_cast<int>(
                      std::lround(std::clamp((tick - left_) * PixelsPerTick(zoom_), -kFar, kFar)));
}

double Arrangement::TickAt(int x) const {
  return left_ + static_cast<double>(x - kHeads) / PixelsPerTick(zoom_);
}

void Arrangement::Look(double left, int down) {
  left_ = std::clamp(left, 0.0, static_cast<double>(project::kLongest));
  const int rows = static_cast<int>(session_.song().tracks.size()) + 1;
  down_ = std::clamp(down, 0, std::max(0, kRuler + rows * kRow - getHeight()));
  canvas_->repaint();
}

void Arrangement::Zoom(double by) { ZoomAround(kHeads + (getWidth() - kHeads) / 2, by); }

void Arrangement::ZoomAround(int x, double by) {
  const double tick = TickAt(x);
  zoom_ = std::clamp(zoom_ * by, kFarthest, kNearest);
  Look(left_ + tick - TickAt(x), down_);
}

engine::Tick Arrangement::Snap(double tick) const {
  const engine::MeterMap meters(session_.song().meters);
  const auto at = std::max(static_cast<engine::Tick>(tick), engine::Tick{0});
  const auto bar = meters.BarAt(at);
  const auto beat = engine::MeterMap::TicksPerBeat(meters.At(at));
  return std::min(bar.start + (at - bar.start + beat / 2) / beat * beat, bar.end);
}

size_t Arrangement::RowAt(int y) const {
  return static_cast<size_t>(std::max(0, (y - kRuler + down_) / kRow));
}

std::optional<Arrangement::Chosen> Arrangement::ClipAt(juce::Point<int> at) const {
  const auto& tracks = session_.song().tracks;
  const auto row = RowAt(at.y);
  if (at.x < kHeads || at.y < kRuler || row >= tracks.size()) return {};
  const auto& places = tracks[row].places;
  // The last is on top.
  const auto place = std::find_if(places.rbegin(), places.rend(), [&](const auto& each) {
    return at.x >= XOf(each.start) && at.x < XOf(each.start + each.length);
  });
  return place == places.rend() ? std::nullopt : std::optional(Chosen{tracks[row].id, *place});
}

void Arrangement::mouseDown(const juce::MouseEvent& event) {
  dragged_ = {};
  loop_ = {};
  const auto at = event.getPosition();
  pressed_ = TickAt(at.x);
  if (at.y < kRuler) return;
  chosen_ = ClipAt(at);
  stretches_ = OnEdge(chosen_, at.x);
  canvas_->repaint();
  const auto& tracks = session_.song().tracks;
  const auto row = RowAt(at.y);
  if (row < tracks.size()) return session_.Select(tracks[row].id);
  if (row == tracks.size() && at.x < kHeads) session_.AddTrack();
}

void Arrangement::mouseDrag(const juce::MouseEvent& event) {
  if (!dragged_ && !loop_ && event.getDistanceFromDragStart() < kShake) return;
  const auto from = event.getMouseDownPosition();
  const double tick = TickAt(event.x);
  const auto snap = [&](double to) {
    return event.mods.isAltDown() ? std::max(engine::Tick{std::llround(to)}, engine::Tick{0})
                                  : Snap(to);
  };
  if (from.y < kRuler) {
    if (from.x < kHeads) return;
    const auto [start, end] = std::minmax({snap(pressed_), snap(tick)});
    loop_ = end - start < engine::kShortestLoop ? std::nullopt
                                                : std::optional(engine::Loop{start, end});
  } else if (!chosen_) {
    dragged_ = {};
  } else {
    const auto& place = chosen_->place;
    dragged_ = place;
    const auto moved = [&](engine::Tick at) {
      return snap(static_cast<double>(at) + tick - pressed_);
    };
    if (stretches_)
      dragged_->length =
          std::max(moved(place.start + place.length) - place.start, engine::kTicksPerBeat);
    else
      dragged_->start = moved(place.start);
  }
  canvas_->repaint();
}

void Arrangement::mouseUp(const juce::MouseEvent& event) {
  const auto dragged = std::exchange(dragged_, std::nullopt);
  const auto loop = std::exchange(loop_, std::nullopt);
  const auto from = event.getMouseDownPosition();
  if (loop) {
    session_.Edit("looping", [loop](auto& song) {
      song.loop = loop;
      song.loops = true;
    });
  } else if (from.y < kRuler && from.x >= kHeads) {
    transport_.GoTo(Snap(TickAt(event.x)));
    Tick();
  } else if (dragged) {
    Change(stretches_ ? "stretching a clip" : "moving a clip", dragged);
  }
  canvas_->repaint();
}

void Arrangement::Change(const juce::String& what, const std::optional<project::Place>& to) {
  if (!chosen_) return;
  const auto [id, from] = *chosen_;
  chosen_ = to ? std::optional(Chosen{id, *to}) : std::nullopt;
  session_.Edit(what, [id, from, to](auto& song) {
    auto* const track = project::Find(song, id);
    if (track == nullptr) return;
    const auto place = std::ranges::find(track->places, from);
    if (place == track->places.end()) return;
    if (to) {
      *place = *to;
      return;
    }
    track->places.erase(place);
    if (std::ranges::count(track->places, from.clip, &project::Place::clip) == 0)
      std::erase_if(track->clips, [&](const auto& clip) { return clip.id == from.clip; });
  });
}

void Arrangement::DeleteClip() { Change("deleting a clip", std::nullopt); }

void Arrangement::DuplicateClip() {
  if (!chosen_) return;
  auto copy = chosen_->place;
  copy.start += copy.length;
  chosen_->place = copy;
  session_.Edit("duplicating a clip", [id = chosen_->track, copy](auto& song) {
    if (auto* const track = project::Find(song, id);
        track && std::ranges::count(track->clips, copy.clip, &project::Clip::id) > 0)
      track->places.push_back(copy);
  });
}

bool Arrangement::OnEdge(const std::optional<Chosen>& clip, int x) const {
  if (!clip) return false;
  const int start = XOf(clip->place.start), end = XOf(clip->place.start + clip->place.length);
  return x >= end - std::min(kEdge, (end - start) / 3);  // Or a short one couldn't be moved.
}

void Arrangement::mouseMove(const juce::MouseEvent& event) {
  setMouseCursor(OnEdge(ClipAt(event.getPosition()), event.x)
                     ? juce::MouseCursor::LeftRightResizeCursor
                     : juce::MouseCursor::NormalCursor);
}

void Arrangement::mouseWheelMove(const juce::MouseEvent& event,
                                 const juce::MouseWheelDetails& wheel) {
  if (event.mods.isCommandDown()) {
    ZoomAround(event.x, std::exp2(wheel.deltaY));
    return Stray();
  }
  const bool turned = event.mods.isShiftDown() && wheel.deltaX == 0.0f;
  const double along = turned ? wheel.deltaY : wheel.deltaX;
  Look(left_ - along * kWheel / PixelsPerTick(zoom_),
       turned ? down_ : down_ - static_cast<int>(std::lround(wheel.deltaY * kWheel)));
  Stray();
}

void Arrangement::mouseMagnify(const juce::MouseEvent& event, float by) {
  ZoomAround(event.x, by);
  Stray();
}

}  // namespace studio
