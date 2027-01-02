#include "domains/media/apps/studio/arrangement.h"

#include <algorithm>
#include <cmath>
#include <tuple>
#include <utility>

#include "domains/media/apps/studio/routes.h"

namespace studio {
namespace {

namespace look = audio::look;
using look::kGrid;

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
    g.setFont(look::Type(look::kSmall));
    const auto& song = view_.session_.song();
    const auto meters = view_.Meters();
    const auto body = getLocalBounds().withTrimmedLeft(kHeads);
    {
      const juce::Graphics::ScopedSaveState saved(g);
      g.reduceClipRegion(body.withTrimmedTop(kRuler));
      for (size_t i = 0; i < song.tracks.size(); ++i)
        if (const int id = song.tracks[i].id; id == view_.session_.track()) {
          // Less while the main one is chosen, as then it is only what the keys play.
          g.setColour(theme.card.withAlpha(id == view_.session_.shown() ? 0.5f : 0.25f));
          g.fillRect(RowOf(i));
        }
      DrawGrid(g, theme, meters, view_.ruler_, body);
      for (size_t i = 0; i < song.tracks.size(); ++i)
        DrawClips(g, theme, song.tracks[i], ColourOf(theme, i), RowOf(i));
      if (const auto& drop = view_.drop_) {
        const auto row = RowOf(drop->row.value_or(song.tracks.size()));
        g.setColour(theme.ink.withAlpha(0.2f));
        g.fillRect(row);
        g.setColour(theme.ink);
        g.fillRect(row.withX(view_.XOf(static_cast<double>(drop->at))).withWidth(2));
      }
      if (const auto& selection = view_.selection_) {
        g.setColour(theme.ink.withAlpha(0.2f));
        g.fillRect(body.withX(view_.XOf(selection->start)).withRight(view_.XOf(selection->end)));
      }
    }
    {
      const juce::Graphics::ScopedSaveState saved(g);
      g.reduceClipRegion(body.withHeight(kRuler));
      DrawLoop(g, theme, song, body.withHeight(kRuler));
      DrawNumbers(g, theme, meters, view_.ruler_, body.withHeight(kRuler));
    }
  }

  juce::Rectangle<int> RowOf(size_t index) const {
    return {kHeads, kRuler + view_.rows_.TopOf(view_.session_.song(), index) - view_.down_,
            getWidth() - kHeads, kRow};
  }

  void DrawLoop(juce::Graphics& g, const look::Theme& theme, const project::Project& song,
                juce::Rectangle<int> ruler) {
    const auto& loop = view_.loop_ ? view_.loop_ : song.loop;
    if (!loop) return;
    const int x = view_.XOf(loop->start);
    g.setColour(theme.blue.withAlpha(view_.loop_ || song.loops ? 1.0f : 0.4f));
    const auto area = ruler.withX(x).withRight(view_.XOf(loop->end));
    g.fillRect(area.withHeight(kGrid / 2));
    g.setColour(theme.blue.withAlpha(view_.loop_ || song.loops ? 0.18f : 0.05f));
    g.fillRect(area);
  }

  void DrawClips(juce::Graphics& g, const look::Theme& theme, const project::Track& track,
                 juce::Colour colour, juce::Rectangle<int> row) {
    for (const auto& there : track.places) {
      const bool chosen = view_.chosen_ == Chosen{track.id, there};
      const auto& place = chosen && view_.dragged_ ? *view_.dragged_ : there;
      const auto clip = std::ranges::find(track.clips, place.clip, &project::Clip::id);
      const int x = view_.XOf(place.start);
      const auto area = row.withX(x).withRight(view_.EndOf(place)).reduced(0, 2);
      if (!g.clipRegionIntersects(area)) continue;
      g.setColour(colour.withAlpha(0.55f));  // So that one under another shows.
      g.fillRoundedRectangle(area.toFloat(), 3.0f);
      const juce::Graphics::ScopedSaveState saved(g);
      g.reduceClipRegion(area);
      if (clip->audio)
        DrawWave(g, theme, *clip, place, area);
      else
        DrawNotes(g, theme, *clip, place, area);
      g.setColour(chosen ? theme.ink : colour);
      g.drawRoundedRectangle(area.toFloat().reduced(0.5f), 3.0f, chosen ? 2.0f : 1.0f);
    }
  }

  void DrawWave(juce::Graphics& g, const look::Theme& theme, const project::Clip& clip,
                const project::Place& place, juce::Rectangle<int> area) {
    const auto& song = view_.session_.song();
    const engine::TempoMap tempo(song.tempo);
    const double whole = clip.audio->seconds;
    const double begins = tempo.SecondsAt(static_cast<double>(place.start)) - place.from;
    const auto into = [&](int x) { return tempo.SecondsAt(view_.TickAt(x)) - begins; };
    const auto* const peaks =
        view_.waves_.Of(project::SoundFile(view_.session_.place(), clip.audio->file));
    const auto visible = g.getClipBounds();
    const float middle = static_cast<float>(area.getCentreY());
    const float tall = static_cast<float>(area.getHeight()) / 2.0f - 2.0f;
    juce::RectangleList<float> wave;
    for (int x = std::max(visible.getX(), area.getX()); x < visible.getRight(); ++x) {
      double from = std::max(into(x), place.from), to = into(x + 1);
      if (place.repeats) {
        const double round = std::floor(from / whole) * whole;
        from -= round;
        to -= round;
        if (to - from >= whole) {  // So far away that each pixel has all of it.
          from = 0;
          to = whole;
        }
        // Where it goes round, unless that is all there would be to see.
        if (to >= whole && 8 * (to - from) < whole) {
          g.setColour(theme.edge.withAlpha(0.5f));
          g.fillRect(x + 1, area.getY(), 1, area.getHeight());
        }
      }
      if (from >= whole) break;
      if (peaks == nullptr) continue;
      const auto [low, high] = peaks->Between(from, to);
      const float top = middle - std::min(high, 1.0f) * tall;
      const float bottom = middle - std::max(low, -1.0f) * tall;
      wave.addWithoutMerging({static_cast<float>(x), top - 0.5f, 1.0f, bottom - top + 1.0f});
    }
    g.setColour(theme.ink);
    g.fillRectList(wave);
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

// Between the tracks and the mixer, which a drag makes higher or lower.
class Arrangement::Divider final : public juce::Component {
 public:
  explicit Divider(Arrangement& view) : view_(view) {
    setComponentID("divider");
    setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
    setRepaintsOnMouseActivity(true);
  }

 private:
  void mouseDown(const juce::MouseEvent&) override { from_ = view_.mixer_.getHeight(); }
  void mouseDrag(const juce::MouseEvent& event) override {
    if (view_.layout_ != Layout::kBoth) return;  // As a key can change that meanwhile.
    view_.height_ = from_ - event.getDistanceFromDragStartY();
    view_.resized();
    view_.height_ = view_.mixer_.getHeight();  // Which may have stopped earlier.
  }
  void mouseUp(const juce::MouseEvent&) override { view_.on_layout(); }

  void paint(juce::Graphics& g) override {
    const auto& theme = look::ThemeOf(*this);
    g.fillAll(theme.card);
    g.setColour(isMouseOverOrDragging() ? theme.ink : theme.muted);
    g.fillRoundedRectangle(getLocalBounds().withSizeKeepingCentre(4 * kGrid, kGrid / 4).toFloat(),
                           1.0f);
  }

  Arrangement& view_;
  int from_ = 0;  // How high the mixer was as the drag began.
};

// An arrow the way that the top of the mixer would go.
class Arrangement::Expand final : public LeftOnly<juce::Button> {
 public:
  explicit Expand(Arrangement& view) : LeftOnly("Full-Height Mixer") {
    setComponentID("expand mixer");
    setTooltip(getButtonText());
    setToggleable(true);
    setWantsKeyboardFocus(false);
    onClick = [&view] { view.ExpandMixer(); };
  }

 private:
  void paintButton(juce::Graphics& g, bool highlighted, bool pressed) override {
    const auto& theme = look::ThemeOf(*this);
    g.setColour(pressed ? theme.key_down : theme.key);
    g.fillRoundedRectangle(getLocalBounds().toFloat(), 3.0f);
    const auto at = getLocalBounds().toFloat().withSizeKeepingCentre(10.0f, 5.0f);
    juce::Path arrow;
    arrow.startNewSubPath(at.getBottomLeft());
    arrow.lineTo(at.getCentreX(), at.getY());
    arrow.lineTo(at.getBottomRight());
    if (getToggleState())
      arrow.applyTransform(juce::AffineTransform::verticalFlip(static_cast<float>(getHeight())));
    g.setColour(highlighted ? theme.ink : theme.muted);
    g.strokePath(arrow, juce::PathStrokeType(2.0f));
  }
};

Arrangement::Arrangement(Session& session, Transport& transport)
    : session_(session),
      transport_(transport),
      canvas_(std::make_unique<Canvas>(*this)),
      heads_(session, rows_),
      mixer_(session, [this](int track) { return heads_.meter(track); }),
      divider_(std::make_unique<Divider>(*this)),
      expand_(std::make_unique<Expand>(*this)),
      mixer_key_(
          "show mixer", "Mixer", [this] { ToggleMixer(); }, true),
      roll_(session, transport) {
  setComponentID("arrangement");
  setTitle("Arrangement");
  addAndMakeVisible(*canvas_);
  canvas_->setComponentID("canvas");
  line_.setComponentID("line");
  addAndMakeVisible(strip_);
  strip_.setComponentID("lanes");
  strip_.setInterceptsMouseClicks(false, true);
  addAndMakeVisible(heads_);
  heads_.on_choose = [this] { Choose({}); };
  rows_.on_change = [this] { Refresh(); };
  session_.on_touched = [this](int plugin, const std::string& parameter) {
    touched_.emplace(plugin, parameter);
  };
  addChildComponent(line_);
  addChildComponent(mixer_);
  mixer_.on_choose = [this] { Choose({}); };
  mixer_.on_forget = [this] { heads_.ForgetTops(); };
  addChildComponent(*divider_);
  addAndMakeVisible(mixer_key_);
  addChildComponent(*expand_);
  addChildComponent(roll_);
  Refresh();
}

Arrangement::~Arrangement() {
  session_.on_touched = [](int, const std::string&) {};
}

juce::Rectangle<int> Arrangement::Top() const {
  if (layout_ != Layout::kBoth) return getLocalBounds();
  const int most = std::max(Mixer::kLeast, getHeight() - kLeast);
  return getLocalBounds().withTrimmedBottom(std::clamp(height_, Mixer::kLeast, most));
}

void Arrangement::resized() {
  const auto top = Top();
  canvas_->setBounds(top);
  heads_.setBounds(top.withTrimmedTop(kRuler).withWidth(kHeads));
  strip_.setBounds(top.withTrimmedTop(kRuler).withTrimmedLeft(kHeads));
  roll_.setBounds(getLocalBounds());
  const bool both = layout_ == Layout::kBoth;
  const auto rest = both ? getLocalBounds().withTop(top.getBottom()) : getLocalBounds();
  mixer_.SetTop(both ? Mixer::kDivider : Mixer::kTop);
  mixer_.setBounds(rest);
  divider_->setBounds(rest.withHeight(Mixer::kDivider));
  auto corner = getLocalBounds().withSize(kHeads, kRuler).reduced(kGrid / 2, kGrid / 2);
  mixer_key_.setBounds(corner.removeFromLeft(8 * kGrid));
  corner.removeFromLeft(kGrid / 2);
  expand_->setBounds(corner.removeFromLeft(3 * kGrid));
  Look(ruler_.left, down_);
}

void Arrangement::Refresh() {
  const auto& song = session_.song();
  if (song_ != session_.songs()) {
    selection_ = {};
    lanes_.clear();
    rows_.CloseAll();
  }
  song_ = session_.songs();
  roll_.Refresh();
  heads_.Refresh();
  if (mixer_.isVisible()) mixer_.Refresh();
  std::erase_if(lanes_, [&](const auto& lane) {
    return !rows_.open(lane->track()) || project::MixOf(song, lane->track()) == nullptr;
  });
  const auto add = [&](int track) {
    if (!rows_.open(track) ||
        std::ranges::any_of(lanes_, [&](const auto& lane) { return lane->track() == track; }))
      return;
    auto& lane = *lanes_.emplace_back(std::make_unique<Lane>(session_, rows_, ruler_, track));
    lane.on_choose = [this] { Choose({}); };
    strip_.addAndMakeVisible(lane);
  };
  for (const auto& track : song.tracks) add(track.id);
  add(engine::kMix);
  for (const auto& lane : lanes_) lane->Refresh();
  std::set<juce::File> sounds;
  for (const auto& track : song.tracks)
    for (const auto& clip : track.clips)
      if (clip.audio) sounds.insert(project::SoundFile(session_.place(), clip.audio->file));
  waves_.Keep(sounds);
  if (roll_.spot()) chosen_ = roll_.spot();  // Which may have moved it, or made it longer.
  if (chosen_) {
    const auto* const track = project::Find(song, chosen_->track);
    if (track == nullptr || std::ranges::count(track->places, chosen_->place) == 0) chosen_ = {};
  }
  if (std::exchange(shown_, session_.track()) != session_.track())
    LookAtTrack();
  else
    Look(ruler_.left, down_);
  line_.Record(transport_.recording());
}

void Arrangement::LookAtTrack() {
  const int row = rows_.TopOfTrack(session_.song(), session_.track());
  const int bottom = row + rows_.HeightOf(session_.track());
  Look(ruler_.left, std::clamp(down_, std::min(row, bottom + kRuler - canvas_->getHeight()), row));
}

void Arrangement::RenameTrack() {
  const auto* const track = project::Find(session_.song(), session_.track());
  if (layout_ == Layout::kMixer && track && track->mover)
    Show(Layout::kTracks);  // As that has no strip.
  if (layout_ == Layout::kMixer) return mixer_.Rename(session_.track());
  LookAtTrack();
  heads_.Rename(session_.track());
}

void Arrangement::Tick() {
  roll_.Tick();
  if (const bool now = transport_.playing(); std::exchange(playing_, now) != now && now)
    heads_.ForgetTops();
  const bool under = roll_.isVisible();  // As that is over all of it.
  heads_.Tick(!under && heads_.isVisible());
  if (!under && mixer_.isVisible()) mixer_.Tick();
  if (waves_.Tick()) canvas_->repaint();
  const double at = transport_.position();
  if (!transport_.playing() || InSight(at)) strayed_ = false;
  const bool lane_held =
      std::ranges::any_of(lanes_, [](const auto& lane) { return lane->dragged(); });
  const auto touched = std::exchange(touched_, {});
  // Several at once are a preset's.
  if (touched.size() == 1 && !lane_held)
    rows_.Touch(session_.song(), touched.begin()->first, touched.begin()->second);
  const bool held = dragged_ || loop_ || selecting_ || lane_held;
  if (transport_.playing() && !InSight(at) && !strayed_ && !held) {
    const auto meters = Meters();
    Look(static_cast<double>(meters.BarAt(static_cast<engine::Tick>(at)).start), down_);
    if (!InSight(at)) Look(at, down_);  // As the bar is longer than the view.
  }
  line_.setVisible(InSight(at) && canvas_->isVisible());
  line_.setBounds(XOf(at), 0, Line::kWidth, canvas_->getHeight());
}

void Arrangement::Look(double left, int down) {
  ruler_.left = std::clamp(left, 0.0, static_cast<double>(project::kLongest));
  const auto& song = session_.song();
  const int all = rows_.TopOf(song, song.tracks.size() + 1) + kRow;
  down_ = std::clamp(down, 0, std::max(0, kRuler + all - canvas_->getHeight()));
  heads_.Scroll(down_);
  PlaceLanes();
  canvas_->repaint();
}

void Arrangement::PlaceLanes() {
  for (const auto& lane : lanes_) {
    const int top = rows_.TopOfTrack(session_.song(), lane->track());
    lane->setBounds(0, top + kRow - down_, strip_.getWidth(), kRow);
    lane->repaint();
  }
}

void Arrangement::Choose(const std::optional<Chosen>& clip) {
  chosen_ = clip;
  for (const auto& lane : lanes_) lane->Unchoose();
  canvas_->repaint();
}

bool Arrangement::point() const {
  return std::ranges::any_of(lanes_, [](const auto& lane) { return lane->chosen().has_value(); });
}

void Arrangement::DeletePoint() {
  for (const auto& lane : lanes_)
    if (lane->chosen()) return lane->Delete();  // Which may make other lanes.
}

void Arrangement::Zoom(double by) {
  if (roll_.spot()) return roll_.Zoom(by);
  ZoomAround(kHeads + (getWidth() - kHeads) / 2, by);
}

void Arrangement::ZoomAround(int x, double by) {
  ruler_.ZoomAround(x, by, kFarthest, kNearest);
  Look(ruler_.left, down_);
}

engine::Tick Arrangement::Beat(double tick) const { return Snap(Meters(), std::max(tick, 0.0)); }

size_t Arrangement::RowAt(int y) const { return rows_.At(session_.song(), y - kRuler + down_); }

std::optional<Arrangement::Chosen> Arrangement::ClipAt(juce::Point<int> at) const {
  const auto& tracks = session_.song().tracks;
  const auto row = RowAt(at.y);
  if (at.x < kHeads || at.y < kRuler || row >= tracks.size()) return {};
  const auto& places = tracks[row].places;
  // The last is on top.
  const auto place = std::find_if(places.rbegin(), places.rend(), [&](const auto& each) {
    return at.x >= XOf(each.start) && at.x < EndOf(each);
  });
  return place == places.rend() ? std::nullopt : std::optional(Chosen{tracks[row].id, *place});
}

Arrangement::Edge Arrangement::EdgeAt(int x, int start, int end) {
  if (OnEdge(x, start, end)) return Edge::kEnd;
  return OnEdge(-x, -end, -start) ? Edge::kStart : Edge::kNone;
}

Arrangement::Grip Arrangement::GripAt(juce::Point<int> at) const {
  const auto& loop = session_.song().loop;
  if (!loop || at.y >= kRuler || at.x < kHeads) return Grip::kDraw;
  const int start = XOf(static_cast<double>(loop->start)),
            end = XOf(static_cast<double>(loop->end));
  if (at.x < start || at.x >= end) return Grip::kDraw;
  const auto edge = EdgeAt(at.x, start, end);
  return edge == Edge::kEnd ? Grip::kEnd : edge == Edge::kStart ? Grip::kStart : Grip::kMove;
}

void Arrangement::mouseDown(const juce::MouseEvent& event) {
  dragged_ = {};
  loop_ = {};
  const auto at = event.getPosition();
  pressed_ = TickAt(at.x);
  const bool ruler = at.y < kRuler;
  if (event.mods.isPopupMenu()) {
    if (!ruler && at.x >= kHeads) show(MenuAt(at), at);
    return;
  }
  const auto clip = ClipAt(at);
  selects_ = event.mods.isShiftDown() || (!ruler && !clip);
  grip_ = GripAt(at);
  if (ruler) return;
  selection_ = {};
  Choose(clip);
  edge_ = EdgeOf(chosen_, at.x);
  const auto& tracks = session_.song().tracks;
  const auto row = RowAt(at.y);
  if (row < tracks.size()) session_.Select(tracks[row].id);
}

void Arrangement::mouseDrag(const juce::MouseEvent& event) {
  if (event.mods.isPopupMenu()) return;
  if (!dragged_ && !loop_ && !selecting_ && event.getDistanceFromDragStart() < kShake) return;
  const auto shown = [this] { return std::tuple(chosen_, dragged_, loop_, selection_); };
  const auto before = shown();
  const auto from = event.getMouseDownPosition();
  const double tick = TickAt(event.x);
  const auto snap = [&](double to) {
    return event.mods.isAltDown() ? std::max(engine::Tick{std::llround(to)}, engine::Tick{0})
                                  : Beat(to);
  };
  const auto moved = [&](engine::Tick at) {
    return snap(static_cast<double>(at) + tick - pressed_);
  };
  if (const auto& loop = session_.song().loop;
      loop && !selects_ && from.y < kRuler && grip_ != Grip::kDraw) {
    const auto least = event.mods.isAltDown() ? engine::kShortestLoop : engine::kTicksPerBeat;
    loop_ = loop;
    if (grip_ == Grip::kEnd) {
      loop_->end = std::max(moved(loop->end), loop->start + least);
    } else if (grip_ == Grip::kStart) {
      loop_->start = std::clamp(moved(loop->start), engine::Tick{0},
                                std::max(engine::Tick{0}, loop->end - least));
    } else {
      loop_->start = moved(loop->start);
      loop_->end = loop_->start + loop->end - loop->start;
    }
  } else if (selects_ || from.y < kRuler) {
    if (from.x < kHeads) return;
    const auto [start, end] = std::minmax({snap(pressed_), snap(tick)});
    selecting_ = selects_;
    if (selecting_) {
      chosen_ = {};
      for (const auto& lane : lanes_) lane->Unchoose();
    }
    (selects_ ? selection_ : loop_) = end - start < engine::kShortestLoop
                                          ? std::nullopt
                                          : std::optional(engine::Loop{start, end});
  } else if (!chosen_) {
    dragged_ = {};
  } else {
    const auto& place = chosen_->place;
    dragged_ = place;
    const auto edge = place.start + (edge_ == Edge::kEnd ? place.length : 0);
    if (edge_ == Edge::kNone)
      dragged_->start = moved(place.start);
    else
      dragged_ = Stretched(static_cast<double>(edge) + tick - pressed_, !event.mods.isAltDown());
  }
  if (shown() != before) canvas_->repaint();
}

void Arrangement::mouseUp(const juce::MouseEvent& event) {
  if (event.mods.isPopupMenu()) return;
  const auto dragged = std::exchange(dragged_, std::nullopt);
  const auto loop = std::exchange(loop_, std::nullopt);
  const auto from = event.getMouseDownPosition();
  if (std::exchange(selecting_, false)) {
    // It is selected already.
  } else if (loop) {
    session_.Edit(grip_ == Grip::kDraw   ? "Set Loop"
                  : grip_ == Grip::kMove ? "Move Loop"
                                         : "Resize Loop",
                  [loop](auto& song) {
                    song.loop = loop;
                    song.loops = true;
                  });
  } else if (from.y < kRuler && from.x >= kHeads) {
    transport_.GoTo(Beat(TickAt(event.x)));
    Tick();
  } else if (dragged) {
    Change(edge_ == Edge::kNone    ? "Move Clip"
           : edge_ == Edge::kStart ? "Trim Clip"
                                   : "Resize Clip",
           dragged);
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
    if (!to) return project::RemovePlace(*track, from);
    const auto place = std::ranges::find(track->places, from);
    if (place != track->places.end()) *place = *to;
  });
}

const project::Clip* Arrangement::ClipOf(const Chosen& chosen) const {
  const auto* const track = project::Find(session_.song(), chosen.track);
  if (track == nullptr) return nullptr;
  const auto clip = std::ranges::find(track->clips, chosen.place.clip, &project::Clip::id);
  return clip == track->clips.end() ? nullptr : &*clip;
}

project::Place Arrangement::Stretched(double to, bool snaps) const {
  const auto& place = chosen_->place;
  const auto* const clip = ClipOf(*chosen_);
  if (clip == nullptr) return place;
  const engine::TempoMap tempo(session_.song().tempo);
  const auto end = place.start + place.length;
  const auto least = std::min(place.length, engine::kTicksPerBeat);
  engine::Tick at = snaps ? Beat(to) : std::llround(std::max(to, 0.0));
  if (edge_ == Edge::kStart)
    return project::From(
        *clip, place,
        std::clamp(at, std::min(project::EarliestOf(*clip, place, tempo), place.start),
                   end - least),
        tempo);
  if (clip->audio && snaps) {
    // Where its file ends is as good a place to stop as a beat.
    auto rest = *clip->audio;
    rest.seconds -= place.from;
    const auto whole = place.start + project::LengthOf(rest, place.start, tempo);
    const auto far = [&](engine::Tick from) { return std::abs(static_cast<double>(from) - to); };
    if (far(whole) < far(at)) at = whole;
  }
  return project::Until(*clip, place, std::max(at, place.start + least), tempo);
}

bool Arrangement::has_notes() const {
  const auto* const clip = chosen_ ? ClipOf(*chosen_) : nullptr;
  return clip && !clip->audio;
}

bool Arrangement::can_split(engine::Tick at) const {
  return chosen_ && at > chosen_->place.start && at < chosen_->place.start + chosen_->place.length;
}

void Arrangement::SplitClip(engine::Tick at) {
  if (!can_split(at)) return;
  const auto* const clip = ClipOf(*chosen_);
  if (clip == nullptr) return;
  const auto from = *chosen_;
  const engine::TempoMap tempo(session_.song().tempo);
  const auto first = project::Until(*clip, from.place, at, tempo);
  auto second = project::From(*clip, from.place, at, tempo);
  auto copy = *clip;
  const bool notes = !clip->audio, open = roll_.spot().has_value();
  if (notes) second.clip = copy.id = session_.NewId();
  chosen_->place = second;
  session_.Edit("Split Clip", [from, first, second, copy, notes](auto& song) {
    auto* const track = project::Find(song, from.track);
    if (track == nullptr) return;
    const auto place = std::ranges::find(track->places, from.place);
    if (place == track->places.end()) return;
    *place = first;
    track->places.insert(place + 1, second);
    if (notes) track->clips.push_back(copy);
  });
  if (!open) return;
  chosen_ = {from.track, second};
  ShowNotes(true);
}

void Arrangement::DeleteClip() { Change("Delete Clip", std::nullopt); }

void Arrangement::DuplicateClip() {
  if (!chosen_) return;
  auto copy = chosen_->place;
  copy.start += copy.length;
  chosen_->place = copy;
  session_.Edit("Duplicate Clip", [id = chosen_->track, copy](auto& song) {
    if (auto* const track = project::Find(song, id);
        track && std::ranges::count(track->clips, copy.clip, &project::Clip::id) > 0)
      track->places.push_back(copy);
  });
}

void Arrangement::BounceClip() {
  if (chosen_) session_.on_bounce({.track = chosen_->track, .clip = chosen_->place});
}

bool Arrangement::linked() const {
  if (!has_notes()) return false;
  const auto* const track = project::Find(session_.song(), chosen_->track);
  return std::ranges::count(track->places, chosen_->place.clip, &project::Place::clip) > 1;
}

void Arrangement::UnlinkClip() {
  if (!linked()) return;
  const auto from = *chosen_;
  chosen_->place.clip = session_.NewId();
  session_.Edit("Make Clip Unique", [from, id = chosen_->place.clip](auto& song) {
    auto* const track = project::Find(song, from.track);
    if (track == nullptr) return;
    const auto place = std::ranges::find(track->places, from.place);
    const auto clip = std::ranges::find(track->clips, from.place.clip, &project::Clip::id);
    if (place == track->places.end() || clip == track->clips.end()) return;
    auto copy = *clip;
    place->clip = copy.id = id;
    track->clips.push_back(std::move(copy));
  });
}

juce::PopupMenu Arrangement::MenuAt(juce::Point<int> at) {
  juce::PopupMenu menu;
  const auto& tracks = session_.song().tracks;
  const auto row = RowAt(at.y);
  const auto* const track = row < tracks.size() ? &tracks[row] : nullptr;
  selection_ = {};
  Choose(ClipAt(at));
  const int id = track ? track->id : 0;
  const bool clips = track && !track->bus && !track->audio;
  session_.Select(id);
  if (chosen_) {
    const bool notes = has_notes();
    if (notes) {
      menu.addItem("Open Piano Roll", [this] { ShowNotes(true); });
      menu.addSeparator();
    }
    const auto here = Beat(TickAt(at.x));
    menu.addItem("Split Clip Here", can_split(here), false, [this, here] { SplitClip(here); });
    menu.addItem("Duplicate Clip", [this] { DuplicateClip(); });
    if (notes) menu.addItem("Make Clip Unique", linked(), false, [this] { UnlinkClip(); });
    menu.addItem("Bounce Clip to New Track", can_bounce(), false, [this] { BounceClip(); });
    menu.addSeparator();
    menu.addItem("Delete Clip", [this] { DeleteClip(); });
    return menu;
  }
  if (clips) {
    menu.addItem("Add Clip", [this, id, tick = TickAt(at.x)] { AddClip(id, tick); });
    menu.addSeparator();
  }
  AddTracks(menu, session_);
  return menu;
}

void Arrangement::Show(Layout layout) {
  const bool changed = std::exchange(layout_, layout) != layout;
  const bool tracks = layout != Layout::kMixer, mixer = layout != Layout::kTracks;
  roll_.Close();  // Or it would cover what was asked for.
  if (!tracks) Choose({});
  mixer_.setVisible(mixer);
  heads_.setVisible(tracks);
  strip_.setVisible(tracks);
  // Or what moves there would have the mixer that is over it drawn again.
  canvas_->setVisible(tracks);
  line_.setVisible(false);  // Until the next Tick.
  divider_->setVisible(tracks && mixer);
  if (mixer) full_ = !tracks;
  mixer_key_.setToggleState(mixer, juce::dontSendNotification);
  expand_->setVisible(mixer);
  expand_->setToggleState(!tracks, juce::dontSendNotification);
  resized();
  if (changed && tracks && mixer) LookAtTrack();  // As they have less room.
  if (mixer) mixer_.Refresh();
  on_layout();
}

void Arrangement::ToggleMixer() {
  Show(mixing() ? Layout::kTracks : full_ ? Layout::kMixer : Layout::kBoth);
}

void Arrangement::ExpandMixer() {
  Show(layout_ == Layout::kMixer ? Layout::kBoth : Layout::kMixer);
}

juce::String Arrangement::Kept() const {
  const char* const name = layout_ == Layout::kTracks ? "tracks"
                           : layout_ == Layout::kBoth ? "both"
                                                      : "mixer";
  return juce::String(name) + " " + juce::String(height_);
}

void Arrangement::Restore(const juce::String& kept) {
  if (const int height = kept.fromFirstOccurrenceOf(" ", false, false).getIntValue(); height > 0)
    height_ = height;
  Show(kept.startsWith("both")    ? Layout::kBoth
       : kept.startsWith("mixer") ? Layout::kMixer
                                  : Layout::kTracks);
}

void Arrangement::ShowNotes(bool show) {
  if (show && has_notes())
    roll_.Open(*chosen_);
  else
    roll_.Close();
}

void Arrangement::mouseDoubleClick(const juce::MouseEvent& event) {
  if (event.mods.isPopupMenu()) return;
  const auto at = event.getPosition();
  const auto& tracks = session_.song().tracks;
  const auto row = RowAt(at.y);
  if (at.x < kHeads || at.y < kRuler || row >= tracks.size() || tracks[row].bus) return;
  chosen_ = ClipAt(at);
  if (tracks[row].audio) return;
  if (!chosen_) AddClip(tracks[row].id, TickAt(at.x));
  ShowNotes(true);
}

void Arrangement::AddClip(int id, double at) {
  const auto* const track = project::Find(session_.song(), id);
  if (track == nullptr) return;
  const auto tick = static_cast<engine::Tick>(at);
  auto [start, end, number] = Meters().BarAt(tick);
  for (const auto& each : track->places) {
    if (each.start <= tick)
      start = std::max(start, each.start + each.length);
    else
      end = std::min(end, each.start);
  }
  const project::Place place{session_.NewId(), start,
                             std::max(end - start, project::kShortestClip)};
  chosen_ = {id, place};
  session_.Edit("Add Clip", [to = *chosen_](auto& song) {
    auto* const track = project::Find(song, to.track);
    if (track == nullptr) return;
    track->clips.push_back({.id = to.place.clip, .name = track->name, .length = to.place.length});
    track->places.push_back(to.place);
  });
}

int Arrangement::EndOf(const project::Place& place) const {
  return std::max(XOf(static_cast<double>(place.start + place.length)),
                  XOf(static_cast<double>(place.start)) + kNarrowest);
}

Arrangement::Edge Arrangement::EdgeOf(const std::optional<Chosen>& clip, int x) const {
  return clip ? EdgeAt(x, XOf(static_cast<double>(clip->place.start)), EndOf(clip->place))
              : Edge::kNone;
}

bool Arrangement::isInterestedInFileDrag(const juce::StringArray&) { return !roll_.spot(); }

Arrangement::Drop Arrangement::DropAt(juce::Point<int> at) const {
  if (layout_ == Layout::kMixer || !Top().contains(at)) return {{}, 0};
  const auto& tracks = session_.song().tracks;
  const auto row = RowAt(at.y);
  return {at.y >= kRuler && row < tracks.size() && tracks[row].audio ? std::optional(row)
                                                                     : std::nullopt,
          at.x < kHeads ? 0 : Beat(TickAt(at.x))};
}

void Arrangement::fileDragMove(const juce::StringArray&, int x, int y) {
  const auto drop = DropAt({x, y});
  if (std::exchange(drop_, drop) != drop) canvas_->repaint();
}

void Arrangement::fileDragExit(const juce::StringArray&) {
  drop_ = {};
  canvas_->repaint();
}

void Arrangement::filesDropped(const juce::StringArray& files, int x, int y) {
  const auto [row, at] = DropAt({x, y});
  fileDragExit(files);
  std::vector<juce::File> sounds;
  for (const auto& file : files) sounds.emplace_back(file);
  session_.AddSounds(sounds, row ? session_.song().tracks[*row].id : 0, at);
}

void Arrangement::mouseMove(const juce::MouseEvent& event) {
  const auto grip = GripAt(event.getPosition());
  setMouseCursor(EdgeOf(ClipAt(event.getPosition()), event.x) != Edge::kNone ||
                         grip == Grip::kStart || grip == Grip::kEnd
                     ? juce::MouseCursor::LeftRightResizeCursor
                     : juce::MouseCursor::NormalCursor);
}

void Arrangement::mouseWheelMove(const juce::MouseEvent& event,
                                 const juce::MouseWheelDetails& wheel) {
  const auto turn = TurnOf(event, wheel);
  ruler_.ZoomAround(event.x, turn.zoom, kFarthest, kNearest);
  Look(ruler_.left + turn.along / ruler_.PerTick(), down_ + turn.down);
  Stray();
}

void Arrangement::mouseMagnify(const juce::MouseEvent& event, float by) {
  ZoomAround(event.x, by);
  Stray();
}

}  // namespace studio
