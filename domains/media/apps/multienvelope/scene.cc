#include "domains/media/apps/multienvelope/scene.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <tuple>

#include "domains/media/libs/audio/ui/look.h"

namespace multienvelope {
namespace {

using audio::look::kGrid;

constexpr int kFramesPerSecond = 30;
constexpr float kReach = 1.25f * kGrid;  // How near the mouse has to be.
constexpr float kTiles = 8.0f * kGrid;   // How tall.
constexpr int kCycle = 128;              // Samples of an LFO's picture.

// Which points and stretches of an ADSR as Scene::Shown lays it out can be dragged.
constexpr int kPeak = 1, kSustain = 2, kLetGo = 3, kEnd = 4;

bool Falls(const Shape& shape, int stretch) { return shape[stretch + 1].y < shape[stretch].y; }

}  // namespace

Scene::Scene(juce::AudioProcessorValueTreeState& state, Drawn& drawn, const Playing& playing,
             const size_t& picked, const audio::Space& space)
    : state_(state),
      drawn_(drawn),
      playing_(playing),
      picked_(picked),
      space_(space),
      reader_(state),
      patch_(reader_.Read()),
      shapes_(drawn.All()),
      seen_picked_(picked) {
  setComponentID("scene");
  setTitle("The shape of one envelope or LFO, to drag, over the last four seconds of all eight");
  startTimerHz(kFramesPerSecond);
}

Scene::~Scene() { LetGo(); }

void Scene::timerCallback() {
  // Only the place of the one with the light on it shows.
  const auto still = std::tuple(patch_, shapes_, seen_picked_, places_[seen_picked_], past_);
  patch_ = reader_.Read();
  shapes_ = drawn_.All();
  seen_picked_ = picked_;
  for (size_t i = 0; i < kOutputs; ++i) {
    places_[i] = playing_.place[i].load();
    std::shift_left(past_[i].begin(), past_[i].end(), 1);
    past_[i].back() = playing_.level[i].load();
  }
  if (still != std::tuple(patch_, shapes_, seen_picked_, places_[seen_picked_], past_)) repaint();
}

juce::Rectangle<float> Scene::Tile(size_t output) const {
  const auto row = getLocalBounds().toFloat().removeFromBottom(kTiles);
  const float each = row.getWidth() / static_cast<float>(kOutputs);
  return {row.getX() + each * static_cast<float>(output), row.getY(), each, row.getHeight()};
}

juce::Rectangle<float> Scene::Plot() const {
  return getLocalBounds().toFloat().withTrimmedBottom(kTiles).reduced(4.0f * kGrid, 3.0f * kGrid);
}

bool Scene::Drawable() const {
  return Envelope() ? patch_.envelopes[picked_].custom
                    : patch_.lfos[picked_ - kEnvelopes].wave == Wave::kCustom;
}

Shape Scene::Shown() const {
  if (Drawable()) return shapes_[picked_];
  if (!Envelope()) return {};
  const auto& ids = id::kEnvelope[picked_];
  const auto& adsr = patch_.envelopes[picked_].adsr;
  const auto third = [&](const char* id) { return state_.getParameter(id)->getValue() / 3.0f; };
  const float peak = third(ids.attack), sustain = peak + third(ids.decay);
  return Shape({{0.0f, 0.0f, adsr.attack_bend},
                {peak, 1.0f, adsr.decay_bend},
                {sustain, adsr.sustain},
                {2.0f / 3.0f, adsr.sustain, adsr.release_bend},
                {2.0f / 3.0f + third(ids.release), 0.0f},
                {1.0f, 0.0f}},
               kLetGo);
}

juce::Point<float> Scene::Spot(float x, float y) const {
  const auto plot = Plot();
  return {plot.getX() + x * plot.getWidth(), plot.getBottom() - y * plot.getHeight()};
}

juce::Point<float> Scene::PlaceOf(juce::Point<float> at) const {
  const auto plot = Plot();
  if (plot.isEmpty()) return {};
  return {std::clamp((at.x - plot.getX()) / plot.getWidth(), 0.0f, 1.0f),
          std::clamp((plot.getBottom() - at.y) / plot.getHeight(), 0.0f, 1.0f)};
}

std::vector<float> Scene::Cycle(const LfoSettings& lfo) const {
  std::vector<float> cycle;
  if (!Repeats(lfo.wave)) return cycle;
  // From its start, a step at a time, to the end that one played once stops at.
  Lfo played(0);
  played.Restart();
  for (int i = 0; i <= kCycle; ++i)
    cycle.push_back(played.Next(lfo.wave, shapes_[picked_], i == 0 ? 0.0f : 1.0f,
                                static_cast<float>(kCycle), 1.0f, audio::LfoRun::kOnce));
  return cycle;
}

std::optional<juce::Point<float>> Scene::Light() const {
  const float place = places_[picked_];
  if (!Envelope()) {
    const auto cycle = Cycle(patch_.lfos[picked_ - kEnvelopes]);
    if (cycle.empty()) return std::nullopt;
    const auto sample =
        std::min(static_cast<size_t>(std::lround(place * kCycle)), cycle.size() - 1);
    return Spot(place, 0.5f + 0.5f * cycle[sample]);
  }
  if (place < 0.0f) return std::nullopt;
  const auto shown = Shown();
  // An ADSR is played without the stretch it holds along.
  int point = static_cast<int>(place);
  if (!Drawable() && point >= kSustain) ++point;
  if (point >= shown.size() - 1) return std::nullopt;
  const float x = std::lerp(shown[point].x, shown[point + 1].x, place - std::floor(place));
  return Spot(
      x, Bent(shown[point].y, shown[point + 1].y, place - std::floor(place), shown[point].bend));
}

Scene::Part Scene::Under(juce::Point<float> at) const {
  using What = Part::What;
  if (!Plot().expanded(kReach).contains(at)) return {};
  const auto shown = Shown();
  const bool adsr = Envelope() && !Drawable();
  if (!adsr && !Drawable()) return {};
  // The nearest point, so that two close together can both be taken.
  Part nearest;
  float least = kReach;
  for (int i = 0; i < shown.size(); ++i) {
    if (adsr && (i < kPeak || i > kEnd)) continue;
    const float away = Spot(shown[i].x, shown[i].y).getDistanceFrom(at);
    if (away <= least) {
      least = away;
      nearest = {What::kPoint, i};
    }
  }
  if (nearest.what == What::kPoint) return nearest;
  const auto place = PlaceOf(at);
  if (std::abs(Spot(place.x, shown.At(place.x)).y - at.y) > kReach) return {};
  for (int i = 0; i + 1 < shown.size(); ++i)
    if (place.x >= shown[i].x && place.x < shown[i + 1].x && shown[i].y != shown[i + 1].y)
      return {What::kStretch, i};
  return {};
}

std::array<const char*, 2> Scene::SetBy(const Part& part) const {
  const auto& ids = id::kEnvelope[picked_];
  if (part.what == Part::What::kStretch)
    return {nullptr, part.index == 0       ? ids.attack_bend
                     : part.index == kPeak ? ids.decay_bend
                                           : ids.release_bend};
  switch (part.index) {
    case kPeak:
      return {ids.attack, nullptr};
    case kSustain:
      return {ids.decay, ids.sustain};
    case kLetGo:
      return {nullptr, ids.sustain};
    default:
      return {ids.release, nullptr};
  }
}

juce::String Scene::HintFor(const Part& part) const {
  using What = Part::What;
  if (part.what == What::kStretch) return "Drag up or down to bend it";
  if (!Drawable()) {
    if (part.what == What::kNothing) return {};
    juce::StringArray sets;
    for (const char* id : SetBy(part))
      if (id != nullptr)
        sets.add(state_.getParameter(id)->getName(32).fromLastOccurrenceOf(" ", false, false));
    return "Drag for the " + sets.joinIntoString(" and ").toLowerCase();
  }
  const auto shown = Shown();
  if (part.what == What::kNothing)
    return shown.size() < Shape::kMost ? "Click for a point, or hold Shift and drag to draw"
                                       : "It has all " + juce::String(Shape::kMost) +
                                             " points. Double-click one to drop it";
  const bool end = part.index == 0 || part.index == shown.size() - 1;
  return juce::String("Drag to move it") + (end ? ""
                                            : Envelope()
                                                ? ", click to hold there, double-click to drop it"
                                                : ", double-click to drop it");
}

void Scene::mouseMove(const juce::MouseEvent& event) {
  for (size_t i = 0; i < kOutputs; ++i)
    if (Tile(i).contains(event.position)) return on_hint("Edit " + NameOf(i));
  on_hint(Plot().expanded(kReach).contains(event.position) ? HintFor(Under(event.position))
                                                           : juce::String());
}

void Scene::Hold(const char* id) {
  auto* const parameter = state_.getParameter(id);
  parameter->beginChangeGesture();
  held_.push_back({parameter, parameter->getValue()});
}

void Scene::LetGo() {
  for (const auto& held : held_)
    if (held.parameter != nullptr) held.parameter->endChangeGesture();
  held_.clear();
  grabbed_ = {};
  drawing_ = false;
}

void Scene::mouseDown(const juce::MouseEvent& event) {
  using What = Part::What;
  LetGo();
  for (size_t i = 0; i < kOutputs; ++i)
    if (Tile(i).contains(event.position)) return on_pick(i);
  if (!Plot().expanded(kReach).contains(event.position)) return;
  // A project or a preset may have brought others since the last frame.
  shapes_ = drawn_.All();
  if (event.getNumberOfClicks() < 2) before_clicks_ = shapes_[picked_];
  from_ = event.position;
  moved_ = false;
  grabbed_ = Under(event.position);
  if (!Drawable()) {
    if (grabbed_.what == What::kNothing) return;
    held_.reserve(2);
    for (const char* id : SetBy(grabbed_))
      // One that isn't set keeps its place in the list.
      id != nullptr ? Hold(id) : held_.push_back({nullptr, 0.0f});
    return;
  }
  Shape shape = shapes_[picked_];
  const auto place = PlaceOf(event.position);
  if (event.mods.isShiftDown()) {
    drawing_ = true;
    grabbed_ = {};
    shape.Draw(place.x, place.y, place.x, place.y);
  } else if (grabbed_.what == What::kNothing) {
    const int added = shape.Add(place.x, place.y);
    if (added == Shape::kNone) return;
    grabbed_ = {What::kPoint, added};
    moved_ = true;  // Or letting go of it would make it the hold.
  } else if (grabbed_.what == What::kStretch) {
    bend_ = shape[grabbed_.index].bend;
  }
  shapes_[picked_] = shape;
  drawn_.Set(picked_, shape);
  repaint();
}

void Scene::mouseDrag(const juce::MouseEvent& event) {
  using What = Part::What;
  if (event.position.getDistanceFrom(from_) > 2.0f) moved_ = true;
  const auto plot = Plot();
  if (plot.isEmpty()) return;
  const float across = (event.position.x - from_.x) / plot.getWidth();
  const float up = (from_.y - event.position.y) / plot.getHeight();
  if (!Drawable()) {
    if (held_.size() != 2) return;
    const bool falls = grabbed_.what == What::kStretch && Falls(Shown(), grabbed_.index);
    // A time has a third of the width to itself, and a bend the whole height.
    const float moves[] = {3.0f * across,
                           grabbed_.what == What::kStretch ? (falls ? 1.0f : -1.0f) * up : up};
    for (size_t i = 0; i < 2; ++i)
      if (held_[i].parameter != nullptr)
        held_[i].parameter->setValueNotifyingHost(
            std::clamp(held_[i].start + moves[i], 0.0f, 1.0f));
    return;
  }
  Shape shape = shapes_[picked_];
  const auto place = PlaceOf(event.position);
  if (drawing_) {
    const auto before = PlaceOf(from_);
    shape.Draw(before.x, before.y, place.x, place.y);
    from_ = event.position;
  } else if (grabbed_.what == What::kPoint) {
    shape.Move(grabbed_.index, place.x, place.y);
  } else if (grabbed_.what == What::kStretch) {
    shape.Bend(grabbed_.index,
               std::clamp(bend_ + (Falls(shape, grabbed_.index) ? 2.0f : -2.0f) * up, -1.0f, 1.0f));
  } else {
    return;
  }
  shapes_[picked_] = shape;
  drawn_.Set(picked_, shape);
  repaint();
}

void Scene::mouseUp(const juce::MouseEvent&) {
  if (Drawable() && Envelope() && !moved_ && grabbed_.what == Part::What::kPoint) {
    Shape shape = shapes_[picked_];
    shape.Hold(grabbed_.index);
    shapes_[picked_] = shape;
    drawn_.Set(picked_, shape);
    repaint();
  }
  LetGo();
}

void Scene::mouseDoubleClick(const juce::MouseEvent& event) {
  // Each of its clicks was one too, and added a point or moved the hold.
  if (Drawable()) shapes_[picked_] = before_clicks_;
  const auto part = Under(event.position);
  if (!Drawable()) {
    if (part.what == Part::What::kNothing) return;
    // Back to where it starts, as a knob goes.
    for (const char* id : SetBy(part)) {
      if (id == nullptr) continue;
      auto* const parameter = state_.getParameter(id);
      parameter->beginChangeGesture();
      parameter->setValueNotifyingHost(parameter->getDefaultValue());
      parameter->endChangeGesture();
    }
    return;
  }
  Shape shape = shapes_[picked_];
  if (part.what == Part::What::kPoint) shape.Remove(part.index);
  if (part.what == Part::What::kStretch) shape.Bend(part.index, 0.0f);
  shapes_[picked_] = before_clicks_ = shape;
  drawn_.Set(picked_, shape);
  repaint();
}

float Scene::Height(size_t output, float level) const {
  const bool both_ways = output >= kEnvelopes && !patch_.lfos[output - kEnvelopes].one_way;
  return std::clamp(both_ways ? 0.5f + 0.5f * level : level, 0.0f, 1.0f);
}

juce::Path Scene::Curve(const Shape& shape) const {
  constexpr int kSteps = 24;
  juce::Path curve;
  curve.startNewSubPath(Spot(shape[0].x, shape[0].y));
  for (int i = 0; i + 1 < shape.size(); ++i)
    for (int step = 1; step <= kSteps; ++step) {
      const float along = static_cast<float>(step) / kSteps;
      curve.lineTo(Spot(std::lerp(shape[i].x, shape[i + 1].x, along),
                        Bent(shape[i].y, shape[i + 1].y, along, shape[i].bend)));
    }
  return curve;
}

juce::Path Scene::History(size_t output, juce::Rectangle<float> box) const {
  juce::Path history;
  const auto& past = past_[output];
  for (size_t i = 0; i < past.size(); ++i) {
    const juce::Point<float> at(
        box.getX() + box.getWidth() * static_cast<float>(i) / static_cast<float>(past.size() - 1),
        box.getBottom() - box.getHeight() * Height(output, past[i]));
    i == 0 ? history.startNewSubPath(at) : history.lineTo(at);
  }
  return history;
}

void Scene::paint(juce::Graphics& g) {
  DrawPlot(g);
  for (size_t i = 0; i < kOutputs; ++i) DrawTile(g, i);
  audio::look::Place(g, space_.nebula.Glass(), getLocalBounds());
}

void Scene::DrawPlot(juce::Graphics& g) const {
  const auto& theme = space_.nebula.theme();
  const auto plot = Plot();
  const auto colour = Envelope() ? space_.envelope_text : space_.lfo_text;
  // A pane of frosted glass for the shape.
  g.setColour(juce::Colours::white.withAlpha(0.72f));
  g.fillRect(plot.expanded(2.0f * kGrid));
  g.setColour(theme.ink.withAlpha(0.12f));
  for (int line = 0; line <= 4; ++line) {
    const float part = static_cast<float>(line) / 4.0f;
    g.fillRect(plot.withHeight(1.0f).withY(plot.getY() + part * plot.getHeight() - 0.5f));
    g.fillRect(plot.withWidth(1.0f).withX(plot.getX() + part * plot.getWidth() - 0.5f));
  }
  const juce::PathStrokeType line(2.0f, juce::PathStrokeType::curved,
                                  juce::PathStrokeType::rounded);
  const auto fill = [&](juce::Path under, float bottom) {
    under.lineTo(plot.getRight(), bottom);
    under.lineTo(plot.getX(), bottom);
    under.closeSubPath();
    g.setColour(colour.withAlpha(0.16f));
    g.fillPath(under);
  };
  if (Envelope() || Drawable()) {
    const auto shown = Shown();
    const auto curve = Curve(shown);
    fill(curve, plot.getBottom());
    g.setColour(colour);
    g.strokePath(curve, line);
    if (shown.hold() != Shape::kNone) {
      // Where it waits for the keys to come up.
      const auto hold = Spot(shown[shown.hold()].x, shown[shown.hold()].y);
      g.setColour(colour.withAlpha(0.5f));
      for (float y = plot.getY(); y < plot.getBottom(); y += kGrid)
        g.fillRect(hold.x - 0.5f, y, 1.0f, 0.5f * kGrid);
    }
    for (int i = 0; i < shown.size(); ++i) {
      if (!Drawable() && (i < kPeak || i > kEnd)) continue;
      const auto dot = juce::Rectangle<float>(1.25f * kGrid, 1.25f * kGrid).withCentre(SpotOf(i));
      g.setColour(juce::Colours::white);
      g.fillEllipse(dot);
      g.setColour(colour);
      g.drawEllipse(dot, i == shown.hold() ? 3.0f : 1.5f);
    }
  } else if (const auto cycle = Cycle(patch_.lfos[picked_ - kEnvelopes]); !cycle.empty()) {
    juce::Path wave;
    for (size_t i = 0; i < cycle.size(); ++i) {
      const auto at = Spot(static_cast<float>(i) / static_cast<float>(cycle.size() - 1),
                           0.5f + 0.5f * cycle[i]);
      i == 0 ? wave.startNewSubPath(at) : wave.lineTo(at);
    }
    g.setColour(colour);
    g.strokePath(wave, line);
  } else {
    const auto history = History(picked_, plot);
    fill(history, plot.getBottom());
    g.setColour(colour);
    g.strokePath(history, line);
  }
  if (const auto light = Light()) {
    const auto moon = juce::Rectangle<float>(2.0f * kGrid, 2.0f * kGrid).withCentre(*light);
    g.setColour(juce::Colours::white);
    g.fillEllipse(moon);
    g.setColour(colour);
    g.drawEllipse(moon, 2.0f);
  }
}

void Scene::DrawTile(juce::Graphics& g, size_t output) const {
  const auto& theme = space_.nebula.theme();
  const auto tile = Tile(output).reduced(0.5f * kGrid);
  const bool picked = output == picked_;
  g.setColour((picked ? juce::Colours::white : theme.menu).withAlpha(picked ? 0.94f : 0.72f));
  g.fillRect(tile);
  if (picked) {
    g.setColour(theme.blue);
    g.fillRect(tile.withHeight(0.25f * kGrid));
  }
  g.setColour(output < kEnvelopes ? space_.envelope_text : space_.lfo_text);
  g.strokePath(History(output, tile.reduced(kGrid).withTrimmedTop(2.5f * kGrid)),
               juce::PathStrokeType(1.5f));
  g.setColour(theme.ink);
  g.setFont(audio::look::Type());
  g.drawText(NameOf(output), tile.withHeight(3.0f * kGrid).reduced(kGrid, 0.0f),
             juce::Justification::centredLeft, false);
}

}  // namespace multienvelope
