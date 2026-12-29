#include "domains/media/apps/squish/scene.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <initializer_list>
#include <limits>
#include <tuple>

#include "domains/media/libs/audio/ui/look.h"

namespace squish {
namespace {

using audio::look::kGrid;

constexpr float kFloorDb = -54.0f;
constexpr float kFramesPerSecond = 30.0f;
constexpr float kFallDb = 24.0f / kFramesPerSecond;  // A frame.
constexpr int kLongestBlock = 8;                     // Frames. 8192 samples take 6.
constexpr int kSilence = 30;                         // Frames, before it says so.
constexpr float kJelly = 6.0f * kGrid;               // Its height, left alone.
constexpr float kDrip = 1.25f * kGrid;               // The icing's, with nothing turned down.
constexpr float kTwoPi = juce::MathConstants<float>::twoPi;

const juce::Colour kWall{0xffd9f0e6};
const juce::Colour kCheck{0xffffffff};
const juce::Colour kCounter{0xfff0dcc0};
const juce::Colour kSprinkles[] = {juce::Colour(0xff2a8f83), juce::Colour(0xffc2184b),
                                   juce::Colour(0xfffaf0e3), juce::Colour(0xff6b4fb3),
                                   juce::Colour(0xffffd76a)};

float ToDb(float gain) {
  return std::max(kFloorDb, juce::Decibels::gainToDecibels(gain, kFloorDb));
}

}  // namespace

void Meter::Add(const audio::CompressorLevels& levels, bool sidechain) {
  heard_.Add(levels.heard);
  out_.Add(levels.out);
  reduction_db_.Add(levels.reduction_db);
  sidechain_ = sidechain;
  added_ = true;
}

std::optional<audio::CompressorLevels> Meter::Take() {
  if (!added_.exchange(false)) return std::nullopt;
  return audio::CompressorLevels{
      .heard = heard_.Take(), .out = out_.Take(), .reduction_db = reduction_db_.Take()};
}

Scene::Scene(juce::AudioProcessorValueTreeState& state, Meter& meter,
             audio::look::Backdrop& backdrop)
    : reader_(state),
      meter_(meter),
      backdrop_(backdrop),
      threshold_(AddHandle(*state.getParameter(id::kThreshold),
                           [this](float start, float up) { return start + up / Drop(1.0f); })),
      ratio_(AddHandle(*state.getParameter(id::kRatio),
                       [this](float start, float up) { return Ratio(start, up); })),
      knee_(*state.getParameter(id::kKnee), [this](float) { repaint(); }),
      sidechain_(*state.getParameter(id::kSidechain), [this](float) { repaint(); }),
      now_{kFloorDb, kFloorDb, 0.0f},
      silent_for_(kSilence) {
  setComponentID("scene");
  setTitle("The last five seconds of sound, and a jelly on the curve that squashes it");
  past_.fill(now_);
  meter_.Take();  // From before anyone looked.
  startTimerHz(static_cast<int>(kFramesPerSecond));
}

void Scene::timerCallback() {
  if (const auto levels = meter_.Take()) {
    last_ = *levels;
    waited_ = 0;
  } else if (++waited_ > kLongestBlock) {
    last_ = {};
  }
  const Frame frame{ToDb(last_.heard), ToDb(last_.out), last_.reduction_db};
  const auto still = std::tuple(now_, Reduction(), past_, Hears());
  now_ = {std::max(frame.heard_db, now_.heard_db - kFallDb),
          std::max(frame.out_db, now_.out_db - kFallDb),
          std::max(frame.reduction_db, now_.reduction_db - kFallDb)};
  tag_.Add(frame.reduction_db);
  std::shift_left(past_.begin(), past_.end(), 1);
  past_.back() = frame;
  connected_ = meter_.sidechain();
  silent_for_ = last_.heard > 1e-4f ? 0 : std::min(silent_for_ + 1, kSilence);
  if (still != std::tuple(now_, Reduction(), past_, Hears())) repaint();
}

float Scene::Height(float db) const {
  return juce::jmap(db, 0.0f, kFloorDb, 4.0f * kGrid,
                    static_cast<float>(getHeight()) - 3.0f * kGrid);
}

juce::Rectangle<float> Scene::Curve() const {
  const float top = Height(0.0f), side = Height(kFloorDb) - top;
  return {static_cast<float>(getWidth()) - 5.0f * kGrid - side, top, side, side};
}

juce::Rectangle<float> Scene::History() const {
  return {0.0f, 0.0f, Curve().getX() - 6.0f * kGrid, Height(kFloorDb)};
}

juce::Point<float> Scene::At(float in_db) const {
  const auto curve = Curve();
  return {
      juce::jmap(std::max(in_db, kFloorDb), kFloorDb, 0.0f, curve.getX(), curve.getRight()),
      Height(std::max(in_db - audio::Compressor::ReductionAt(in_db, reader_.Read()), kFloorDb))};
}

juce::Rectangle<float> Scene::Line() const {
  return History().withHeight(0.5f * kGrid).withY(Height(threshold_.Value()) - 0.25f * kGrid);
}

juce::Rectangle<float> Scene::Bead() const {
  return juce::Rectangle<float>(1.75f * kGrid, 1.75f * kGrid).withCentre(At(0.0f));
}

juce::Rectangle<float> Scene::Jelly() const {
  const float squash = 1.0f - std::exp(-now_.reduction_db / 10.0f);
  const float width = kJelly * (1.0f + 0.7f * squash), height = kJelly * (1.0f - 0.55f * squash);
  const float in_db = std::min(now_.heard_db, 0.0f);
  const float foot = Height(std::max(in_db - now_.reduction_db, kFloorDb));
  return {At(in_db).x - width / 2.0f, foot - height, width, height};
}

// The end of the curve is down by a part of what it would be if nothing more came out, and
// the ratio sets which part.
float Scene::Ratio(float start, float up) const {
  auto settings = reader_.Read();
  settings.ratio = std::numeric_limits<float>::infinity();
  const float most = audio::Compressor::ReductionAt(0.0f, settings);
  if (most < 0.1f) return start;
  const float part = 1.0f - 1.0f / start - up / Drop(1.0f) / most;
  return 1.0f / std::clamp(1.0f - part, 0.01f, 1.0f);
}

audio::Draggable::Handle* Scene::Under(juce::Point<float> at) {
  if (Bead().expanded(0.75f * kGrid).contains(at)) return &ratio_;
  return Line().expanded(0.0f, 0.75f * kGrid).contains(at) ? &threshold_ : nullptr;
}

juce::String Scene::Hears() const {
  if (!reader_.Read().external) return "Hears the track";
  if (!connected_) return "No sidechain, so it hears the track";
  return silent_for_ < kSilence ? "Hears the sidechain" : "Hears the sidechain, which is silent";
}

void Scene::paint(juce::Graphics& g) {
  const auto all = getLocalBounds().toFloat();
  g.fillAll(kWall);
  DrawGingham(g, all.withBottom(Height(kFloorDb)), 2.0f * kGrid);
  DrawScale(g);
  DrawLevel(g, &Frame::heard_db, kCustard);
  DrawLevel(g, &Frame::out_db, kJam);
  DrawIcing(g);
  DrawHeard(g);
  DrawLine(g);
  DrawKey(g);
  DrawCurve(g);
  DrawTag(g);
  audio::look::Place(g, backdrop_.Glass(), getLocalBounds());
}

void DrawGingham(juce::Graphics& g, juce::Rectangle<float> area, float check) {
  g.setColour(kCheck.withAlpha(0.34f));
  for (float x = area.getX(); x < area.getRight(); x += 2.0f * check)
    g.fillRect(area.withX(x).withWidth(check));
  for (float y = area.getY(); y < area.getBottom(); y += 2.0f * check)
    g.fillRect(area.withY(y).withHeight(std::min(check, area.getBottom() - y)));
}

void Scene::DrawScale(juce::Graphics& g) const {
  const auto curve = Curve();
  g.setColour(kCream.withAlpha(0.75f));
  g.fillRect(curve);
  g.setFont(Letters());
  for (int db = 0; db > static_cast<int>(kFloorDb); db -= 12) {
    const float y = Height(static_cast<float>(db));
    g.setColour(kPlum.withAlpha(0.13f));
    g.fillRect(0.0f, y - 0.5f, History().getRight(), 1.0f);
    g.fillRect(curve.withHeight(1.0f).withY(y - 0.5f));
    g.fillRect(curve.withWidth(1.0f).withX(curve.getBottom() - y + curve.getX() - 0.5f));
    g.setColour(kPlum.withAlpha(0.8f));
    g.drawText(juce::String(db),
               juce::Rectangle<float>(3.5f * kGrid, 2.0f * kGrid)
                   .withCentre({History().getRight() + 1.75f * kGrid, y}),
               juce::Justification::centred, false);
  }
}

juce::Path Scene::Top(float Frame::*level) const {
  const auto area = History();
  const float each = area.getWidth() / static_cast<float>(past_.size());
  juce::Path top;
  top.startNewSubPath(0.0f, std::max(3.0f, Height(past_.front().*level)));
  for (size_t i = 0; i < past_.size(); ++i)
    top.lineTo((static_cast<float>(i) + 0.5f) * each, std::max(3.0f, Height(past_[i].*level)));
  top.lineTo(area.getRight(), std::max(3.0f, Height(past_.back().*level)));
  return top;
}

void Scene::DrawLevel(juce::Graphics& g, float Frame::*level, juce::Colour colour) const {
  const auto area = History();
  juce::Path filled = Top(level);
  filled.lineTo(area.getBottomRight());
  filled.lineTo(area.getBottomLeft());
  filled.closeSubPath();
  g.setColour(colour);
  g.fillPath(filled);
}

// Over the icing and the jam, as the line is set against it.
void Scene::DrawHeard(juce::Graphics& g) const {
  const juce::Graphics::ScopedSaveState clip(g);
  g.reduceClipRegion(History().toNearestInt());
  const auto top = Top(&Frame::heard_db);
  g.setColour(kPlum.withAlpha(0.6f));
  g.strokePath(top, juce::PathStrokeType(4.5f, juce::PathStrokeType::curved));
  g.setColour(kCustard);
  g.strokePath(top, juce::PathStrokeType(2.5f, juce::PathStrokeType::curved));
}

void Scene::DrawIcing(juce::Graphics& g) const {
  const auto area = History();
  const float each = area.getWidth() / static_cast<float>(past_.size());
  juce::Path edge;
  edge.startNewSubPath(0.0f, kDrip + Drop(past_.front().reduction_db));
  for (size_t i = 0; i < past_.size(); ++i)
    edge.lineTo((static_cast<float>(i) + 0.5f) * each, kDrip + Drop(past_[i].reduction_db));
  edge.lineTo(area.getRight(), kDrip + Drop(past_.back().reduction_db));
  juce::Path icing = edge.createPathWithRoundedCorners(2.0f * each);
  const auto lip = icing;
  icing.lineTo(area.getRight(), 0.0f);
  icing.lineTo(0.0f, 0.0f);
  icing.closeSubPath();
  g.setColour(kIcing);
  g.fillPath(icing);
  g.setColour(kPlum.withAlpha(0.45f));
  g.strokePath(lip, juce::PathStrokeType(1.5f));
  juce::Random random(3);  // The same sprinkles every time.
  for (float x = 0.5f * kGrid; x < area.getRight() - kGrid; x += 1.5f * kGrid) {
    const float y = 2.5f + 4.0f * random.nextFloat(), turn = kTwoPi * random.nextFloat();
    const juce::Point<float> middle(x + 4.0f * random.nextFloat(), y);
    const auto end = juce::Point(2.5f, 0.0f).rotatedAboutOrigin(turn);
    g.setColour(kSprinkles[static_cast<size_t>(random.nextInt(std::size(kSprinkles)))]);
    juce::Path sprinkle;
    sprinkle.startNewSubPath(middle - end);
    sprinkle.lineTo(middle + end);
    g.strokePath(sprinkle, {2.2f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded});
  }
}

// Liquorice, with a sweet to hold it by.
void Scene::DrawLine(juce::Graphics& g) const {
  const auto line = Line();
  const bool held = over() == &threshold_;
  g.setColour(kCream.withAlpha(0.9f));
  g.fillRoundedRectangle(line.expanded(0.0f, 1.0f), 3.0f);
  g.setColour(kPlum.brighter(held ? 0.4f : 0.0f));
  g.fillRoundedRectangle(line.reduced(0.0f, 0.75f), 2.0f);
  const auto sweet = juce::Rectangle<float>(3.0f * kGrid, 1.75f * kGrid)
                         .withCentre({line.getRight() - 3.0f * kGrid, line.getCentreY()});
  g.fillRoundedRectangle(sweet, 0.6f * kGrid);
  g.setColour(kCream);
  g.drawRoundedRectangle(sweet, 0.6f * kGrid, 1.5f);
  for (float y : {-2.0f, 2.0f})
    g.fillRect(juce::Rectangle<float>(10.0f, 1.5f).withCentre(sweet.getCentre().translated(0, y)));
}

void Scene::DrawCurve(juce::Graphics& g) const {
  const auto area = Curve();
  g.setColour(kPlum.withAlpha(0.3f));  // As it would be, left alone.
  g.drawLine({area.getBottomLeft(), area.getTopRight()}, 1.0f);
  juce::Path curve;
  curve.startNewSubPath(At(kFloorDb));
  for (float db = kFloorDb + 0.5f; db <= 0.0f; db += 0.5f) curve.lineTo(At(db));
  juce::Path under = curve;
  under.lineTo(area.getBottomRight());
  under.lineTo(area.getBottomLeft());
  under.closeSubPath();
  g.setColour(kJam.withAlpha(0.16f));
  g.fillPath(under);
  g.setColour(kJam);
  g.strokePath(curve, juce::PathStrokeType(3.0f, juce::PathStrokeType::curved));
  DrawJelly(g, Jelly(), {.squash = std::min(1.0f, now_.reduction_db / 12.0f)});
  const auto bead = Bead();
  g.setColour(kCream);
  g.fillEllipse(bead.expanded(1.5f));
  g.setColour(kPlum.brighter(over() == &ratio_ ? 0.4f : 0.0f));
  g.fillEllipse(bead);
  g.setColour(kCream.withAlpha(0.6f));
  g.fillEllipse(bead.getProportion(juce::Rectangle<float>(0.22f, 0.18f, 0.3f, 0.25f)));
}

void Scene::DrawTag(juce::Graphics& g) const {
  const auto tag = juce::Rectangle<float>(13.0f * kGrid, audio::ReductionTag::kHeight)
                       .withPosition(Curve().getPosition().translated(kGrid, -2.0f * kGrid));
  tag_.Draw(g, tag, kPlum, kCream);
}

juce::Rectangle<float> Scene::HearsArea() const {
  return {4.0f * kGrid, Height(kFloorDb), 32.0f * kGrid, 3.0f * kGrid};
}

// The counter, with what the colours are.
void Scene::DrawKey(juce::Graphics& g) const {
  const auto counter = getLocalBounds().toFloat().withTop(Height(kFloorDb));
  g.setColour(kCounter);
  g.fillRect(counter);
  g.setColour(kPlum.withAlpha(0.2f));
  g.fillRect(counter.withHeight(1.0f));
  g.setFont(Letters());
  const auto hears = HearsArea();
  for (const auto& [area, words, colour] :
       {std::tuple(hears, Hears(), kCustard),
        std::tuple(hears.translated(hears.getWidth() + 4.0f * kGrid, 0.0f).withWidth(12.0f * kGrid),
                   juce::String("Comes out"), kJam)}) {
    const auto dot = juce::Rectangle<float>(1.25f * kGrid, 1.25f * kGrid)
                         .withCentre({area.getX() - 1.25f * kGrid, area.getCentreY()});
    g.setColour(colour);
    g.fillEllipse(dot);
    g.setColour(kPlum.withAlpha(0.6f));
    g.drawEllipse(dot, 1.0f);
    g.setColour(kPlum);
    g.drawText(words, area, juce::Justification::centredLeft, false);
  }
}

void DrawJelly(juce::Graphics& g, juce::Rectangle<float> area, const Mood& mood) {
  // Drawn on a square of 100. Whatever is higher leans further.
  const auto at = [&](float x, float y) {
    const float up = std::max(0.0f, (100.0f - y) / 100.0f);
    return area.getRelativePoint(x / 100.0f + mood.wobble * std::pow(up, 1.5f), y / 100.0f);
  };
  // Half its width at a height, `up` from 0 to 1: a wide ring, and a dome on that.
  constexpr float kTop = 22.0f;  // Under the cream.
  const auto half = [](float up) {
    const float ring = up < 0.34f
                           ? 40.0f + 9.0f * std::sqrt(std::sin(juce::MathConstants<float>::pi *
                                                               std::clamp(up / 0.34f, 0.0f, 1.0f)))
                           : 0.0f;
    const float dome = 38.0f * std::sqrt(1.0f - std::pow(up, 4.0f));
    return std::max(ring, dome);
  };
  // What lies between two parts of the way across.
  const auto strip = [&](float left, float right, float low, float high, juce::Colour colour) {
    constexpr int kSteps = 40;
    juce::Path path;
    for (int side = 0; side < 2; ++side)
      for (int i = 0; i <= kSteps; ++i) {
        const float along = static_cast<float>(side == 0 ? i : kSteps - i) / kSteps;
        const float up = low + (high - low) * along;
        const auto point =
            at(50.0f + (side == 0 ? left : right) * half(up), 100.0f - up * (100.0f - kTop));
        side == 0 && i == 0 ? path.startNewSubPath(point) : path.lineTo(point);
      }
    path.closeSubPath();
    g.setColour(colour);
    g.fillPath(path);
  };
  const auto blob = [&](juce::Colour colour, float x, float y, float wide, float tall) {
    constexpr int kSteps = 28;
    juce::Path path;
    for (int i = 0; i < kSteps; ++i) {
      const float turn = kTwoPi * static_cast<float>(i) / kSteps;
      const auto point = at(x + 0.5f * wide * std::cos(turn), y + 0.5f * tall * std::sin(turn));
      i == 0 ? path.startNewSubPath(point) : path.lineTo(point);
    }
    path.closeSubPath();
    g.setColour(colour);
    g.fillPath(path);
  };
  const float thick = std::min(area.getWidth(), area.getHeight()) / 100.0f;
  const auto line = [&](std::initializer_list<juce::Point<float>> points, juce::Colour colour,
                        float width) {
    const auto* const p = points.begin();
    juce::Path path;
    path.startNewSubPath(at(p[0].x, p[0].y));
    path.quadraticTo(at(p[1].x, p[1].y), at(p[2].x, p[2].y));
    g.setColour(colour);
    g.strokePath(path,
                 {width * thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded});
  };

  strip(-1.0f, 1.0f, 0.0f, 1.0f, kJam);
  // Flutes, lighter where the light comes through.
  strip(-0.92f, -0.62f, 0.02f, 0.97f, kJam.brighter(0.35f));
  strip(-0.3f, 0.3f, 0.02f, 0.99f, kJam.brighter(0.2f));
  strip(0.62f, 0.92f, 0.02f, 0.97f, kJam.darker(0.25f));
  strip(-1.0f, 1.0f, 0.0f, 0.05f, kJam.darker(0.4f));
  strip(-0.82f, -0.7f, 0.42f, 0.86f, juce::Colours::white.withAlpha(0.7f));

  // Cream, and a cherry.
  for (float x : {38.0f, 62.0f, 50.0f}) blob(kCream, x, 23.0f, 22.0f, 14.0f);
  blob(kCream, 50.0f, 17.0f, 20.0f, 14.0f);
  line({{51.0f, 7.0f}, {54.0f, 0.0f}, {62.0f, -3.0f}}, juce::Colour(0xff4c7a3a), 2.2f);
  blob(juce::Colour(0xffd3122f), 50.0f, 10.0f, 15.0f, 15.0f);
  blob(juce::Colours::white.withAlpha(0.8f), 47.0f, 7.0f, 4.0f, 3.5f);

  for (float side : {-1.0f, 1.0f}) {
    const float x = 50.0f + side * 15.0f;
    blob(kIcing.withAlpha(0.35f + 0.5f * mood.squash), 50.0f + side * 24.0f, 61.0f, 11.0f, 7.0f);
    if (mood.squash > 0.4f) {
      for (float up : {-4.5f, 4.5f})
        line({{x + side * 4.5f, 51.0f + up}, {x, 51.0f + up / 2.0f}, {x - side * 4.5f, 51.0f}},
             kPlum, 3.0f);
    } else if (mood.blink) {
      line({{x - 5.0f, 51.0f}, {x, 54.0f}, {x + 5.0f, 51.0f}}, kPlum, 3.0f);
    } else {
      blob(kPlum, x, 51.0f, 9.0f, 11.0f);
      blob(juce::Colours::white, x - 1.5f, 48.5f, 3.4f, 3.4f);
    }
  }
  line({{41.0f, 60.0f}, {50.0f, 70.0f}, {59.0f, 60.0f}}, kPlum, 3.0f);
}

}  // namespace squish
