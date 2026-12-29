#include "domains/media/apps/hopscotch/scene.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

#include "domains/media/libs/audio/dsp/delay.h"
#include "domains/media/libs/audio/plugin/parameters.h"
#include "domains/media/libs/audio/ui/look.h"

namespace hopscotch {
namespace {

using audio::Delay;
using audio::look::kGrid;

constexpr int kLongestBlock = 8;                             // Frames. 8192 samples take 6.
constexpr float kStart = 5.0f * kGrid, kEnd = 5.0f * kGrid;  // Room at either side.
constexpr float kSquare = 9.0f * kGrid;                      // The first one's side.
constexpr float kHop = 14.0f * kGrid;                        // How high the first is.
constexpr float kApart = 2.5f * kGrid;                       // From the middle, in ping-pong.
constexpr float kSmallest = 6.0f;
constexpr float kFloorDb = -48.0f;
constexpr float kLine = 2.5f;

juce::Path Rounded(juce::Rectangle<float> area) {
  juce::Path path;
  path.addRoundedRectangle(area, std::min(5.0f, 0.12f * area.getWidth()));
  return path;
}

}  // namespace

void Meter::Add(float peak, const audio::Song& song) {
  peak_.Add(peak);
  bpm_ = song.bpm;
  bar_ = song.bar;
  added_ = true;
}

std::optional<float> Meter::Take() {
  if (!added_.exchange(false)) return std::nullopt;
  return peak_.Take();
}

Scene::Scene(juce::AudioProcessorValueTreeState& state, Meter& meter,
             audio::look::Backdrop& backdrop)
    : reader_(state),
      meter_(meter),
      backdrop_(backdrop),
      note_(AddHandle(
          *state.getParameter(id::kNote),
          [this](float start, float right) { return Note(start, right); }, Way::kAcross)),
      time_(AddHandle(
          *state.getParameter(id::kTime),
          [this](float start, float right) { return SecondsAt(Across(start) + right); },
          Way::kAcross)),
      feedback_(AddHandle(*state.getParameter(id::kFeedback),
                          [](float start, float up) { return start + up / kHop; })),
      ping_pong_(*state.getParameter(id::kPingPong), [this](float) { repaint(); }),
      low_cut_(*state.getParameter(id::kLowCut), [this](float) { repaint(); }),
      high_cut_(*state.getParameter(id::kHighCut), [this](float) { repaint(); }),
      song_(meter.song()) {
  setComponentID("scene");
  setTitle("A square for each repeat, where it lands, and a stone that hops between them");
  meter_.Take();  // From before anyone looked.
  startTimerHz(kFramesPerSecond);
}

void Scene::timerCallback() {
  if (const auto peak = meter_.Take()) {
    last_ = *peak;
    waited_ = 0;
  } else if (++waited_ > kLongestBlock) {
    last_ = 0.0f;
  }
  const auto before = past_;
  std::shift_right(past_.begin(), past_.end(), 1);
  past_.front() = last_;
  ++frame_;
  const auto song = meter_.song();
  const bool same = song.bpm == song_.bpm && song.bar == song_.bar;
  song_ = song;
  if (!same || past_ != before) repaint();
}

// Closer together the further out, so that a short time has room and a long one fits.
float Scene::Across(float seconds) const {
  const float length = static_cast<float>(getWidth()) - kStart - kEnd;
  return kStart + length * std::sqrt(seconds / Delay::kLongest);
}

float Scene::SecondsAt(float x) const {
  const float length = static_cast<float>(getWidth()) - kStart - kEnd;
  const float along = std::clamp((x - kStart) / length, 0.0f, 1.0f);
  return std::max(Delay::kShortest, Delay::kLongest * along * along);
}

float Scene::Ground() const { return static_cast<float>(getHeight()) - 13.0f * kGrid; }

std::vector<Scene::Square> Scene::Squares() const {
  const auto settings = Settings();
  std::vector<Square> squares;
  float level = 1.0f;
  // Far enough apart to tell one from the next.
  for (int i = 1; level > 0.001f; ++i, level *= settings.feedback) {
    const float seconds = settings.time_s * static_cast<float>(i);
    if (seconds > Delay::kLongest * 1.0001f) break;
    const float room = Across(seconds + settings.time_s) - Across(seconds);
    // Gentler than the level, so that the quiet ones can still be seen.
    const float size = std::min(kSquare * std::pow(level, 0.4f), 0.92f * room);
    if (i > 1 && size < kSmallest) break;
    const float side = settings.ping_pong ? (i % 2 == 1 ? -kApart : kApart) : 0.0f;
    squares.push_back({juce::Rectangle<float>(std::max(size, kSmallest), std::max(size, kSmallest))
                           .withCentre({Across(seconds), Ground() + side}),
                       seconds, level});
  }
  return squares;
}

// At the top of the second hop, wherever that is.
juce::Rectangle<float> Scene::Stone() const {
  const auto settings = Settings();
  const float to = std::min(2.0f * settings.time_s, Delay::kLongest);
  return juce::Rectangle<float>(2.75f * kGrid, 2.75f * kGrid)
      .withCentre(
          {(Across(settings.time_s) + Across(to)) / 2.0f, Ground() - kHop * settings.feedback});
}

float Scene::Loudness(float seconds, float gain) const {
  const auto frame = static_cast<size_t>(std::lround(seconds * kFramesPerSecond));
  const float db =
      juce::Decibels::gainToDecibels(past_[std::min(frame, past_.size() - 1)] * gain, kFloorDb);
  return std::clamp(1.0f - db / kFloorDb, 0.0f, 1.0f);
}

// The nearest to where the mouse is. Never "Off", which has no place. Where notes meet, it is
// the one it was, or else the shortest, which isn't halved.
float Scene::Note(float start, float right) const {
  const auto place = [&](size_t i) { return Across(Delay::SecondsOf(kNotes[i], song_)); };
  size_t nearest = static_cast<size_t>(juce::roundToInt(start)) - 1;
  const float to = place(nearest) + right;
  for (size_t i = kNotes.size(); i-- > 0;)
    if (std::abs(place(i) - to) < std::abs(place(nearest) - to)) nearest = i;
  return static_cast<float>(nearest + 1);
}

audio::Draggable::Handle* Scene::Under(juce::Point<float> at) {
  if (Stone().expanded(0.5f * kGrid).contains(at)) return &feedback_;
  if (!Squares().front().area.expanded(0.5f * kGrid).contains(at)) return nullptr;
  return reader_.synced() ? &note_ : &time_;
}

juce::String Scene::Every() const {
  return "A hop every " + audio::kQuickSeconds.format(Settings().time_s, 0);
}

juce::String Scene::Fades() const {
  const double tail = Delay::Tail(Settings());
  if (std::isinf(tail)) return "Never fades";
  return "Fades in " +
         (tail < 100.0 ? juce::String(tail, 1) + " s" : juce::String(tail / 60.0, 1) + " min");
}

void Scene::paint(juce::Graphics& g) {
  const auto squares = Squares();
  DrawScale(g);
  DrawDust(g);
  DrawHops(g, squares);
  DrawSquares(g, squares);
  audio::look::Place(g, backdrop_.Glass(), getLocalBounds());
}

void Scene::DrawScale(juce::Graphics& g) const {
  const auto& theme = backdrop_.theme();
  const float low = static_cast<float>(getHeight()) - 6.5f * kGrid;
  g.setFillType(box_->White(0.55f));
  juce::Path marks;
  marks.addLineSegment({kStart, low, Across(Delay::kLongest), low}, 1.5f);
  g.fillPath(marks);
  g.setFont(audio::look::Type());
  for (float seconds : {0.0f, 0.1f, 0.25f, 0.5f, 1.0f, 2.0f, 3.0f, 4.0f}) {
    const float x = Across(seconds);
    g.setFillType(box_->White(0.8f));
    g.fillRect(juce::Rectangle<float>(1.5f, 7.0f).withCentre({x, low}));
    g.setColour(theme.muted);
    g.drawText(
        seconds == 0.0f ? juce::String("0") : juce::String(seconds) + " s",
        juce::Rectangle<float>(6.0f * kGrid, 2.0f * kGrid).withCentre({x, low + 1.5f * kGrid}),
        juce::Justification::centred, false);
  }
  // Over a shade of its own, to read on the tarmac.
  auto words = getLocalBounds().toFloat().removeFromBottom(3.5f * kGrid);
  g.setColour(theme.menu.withAlpha(0.9f));
  g.fillRect(words);
  words.reduce(2.0f * kGrid, 0.0f);
  g.setColour(theme.ink);
  g.drawText(Every(), words, juce::Justification::centredLeft, false);
  g.drawText(Fades(), words, juce::Justification::centredRight, false);
}

// Fading as it goes, as the repeats do. Each puff keeps its shape.
void Scene::DrawDust(juce::Graphics& g) const {
  constexpr int kSpecks = 9;
  const auto settings = Settings();
  for (int i = 0; i < kFrames; ++i) {
    const float seconds = static_cast<float>(i) / kFramesPerSecond;
    const float hops = std::max(0.0f, seconds / settings.time_s - 1.0f);
    const float loud = Loudness(seconds, hops == 0.0f ? 1.0f : std::pow(settings.feedback, hops));
    if (loud == 0.0f) continue;
    juce::Random random(frame_ - i);
    for (int speck = 0; speck < kSpecks; ++speck) {
      const float x = Across(seconds + random.nextFloat() / kFramesPerSecond);
      const float off = 2.0f * random.nextFloat() - 1.0f;
      const float size = 1.0f + 2.2f * random.nextFloat();
      g.setColour(kWhite.withAlpha(1.0f - 0.5f * std::abs(off)));
      g.fillEllipse(juce::Rectangle<float>(size, size)
                        .withCentre({x, Ground() + 4.0f * kGrid * loud * off * std::abs(off)}));
    }
  }
}

void Scene::DrawHops(juce::Graphics& g, const std::vector<Square>& squares) const {
  juce::Path hops;
  juce::Point<float> from(kStart, Ground());
  float high = kHop;
  for (const auto& square : squares) {
    const auto to = square.area.getCentre();
    hops.startNewSubPath(from);
    // The top of the curve is halfway to its corner.
    hops.quadraticTo({(from.x + to.x) / 2.0f, Ground() - 2.0f * high}, to);
    high = kHop * square.level * Settings().feedback;
    from = to;
  }
  constexpr float kDashes[] = {7.0f, 6.0f};
  juce::Path dashed;
  juce::PathStrokeType(kLine, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)
      .createDashedStroke(dashed, hops, kDashes, 2);
  g.setFillType(box_->White(0.85f));
  g.fillPath(dashed);
  g.fillPath(Rounded(juce::Rectangle<float>(4.0f, kSquare).withCentre({kStart, Ground()})));
}

void Scene::DrawSquares(juce::Graphics& g, const std::vector<Square>& squares) const {
  const auto& theme = backdrop_.theme();
  for (size_t i = squares.size(); i-- > 0;) {
    const auto& [area, seconds, level] = squares[i];
    const auto shape = Rounded(area);
    g.setColour(theme.menu.withAlpha(0.7f));
    g.fillPath(shape);
    g.setFillType(box_->Stick(i, Loudness(seconds, level)));
    g.fillPath(shape);
    const bool lit = i == 0 && over() != nullptr && over() != &feedback_;
    g.setFillType(i == 0 ? box_->Stick(0) : box_->White(0.95f));
    g.strokePath(shape, juce::PathStrokeType(i == 0 ? (lit ? 6.0f : 4.0f) : kLine));
    if (area.getWidth() < 2.0f * kGrid) continue;
    // Dark on a lit square and light on a dark one.
    g.setColour(Loudness(seconds, level) > 0.65f ? theme.name : theme.ink);
    g.setFont(
        audio::look::Type().withPointHeight(std::clamp(0.42f * area.getWidth(), 9.0f, 26.0f)));
    g.drawText(juce::String(i + 1), area, juce::Justification::centred, false);
  }
  const auto stone = Stone();
  if (over() == &feedback_) {
    g.setColour(theme.ink.withAlpha(0.5f));
    g.drawEllipse(stone.expanded(3.0f), 2.0f);
  }
  DrawStone(g, stone.getCentre(), stone.getWidth(), theme.blue);
}

}  // namespace hopscotch
