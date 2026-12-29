#include "domains/media/apps/squish/scene.h"

#include <algorithm>
#include <cmath>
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
constexpr float kMoon = 5.0f * kGrid;                // Its width, left alone.
constexpr float kDusk = 0.75f * kGrid;  // How much night there is with nothing turned down.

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

Scene::Scene(juce::AudioProcessorValueTreeState& state, Meter& meter, const audio::Space& space,
             const juce::Image& moon)
    : reader_(state),
      meter_(meter),
      space_(space),
      moon_(moon),
      threshold_(AddHandle(*state.getParameter(id::kThreshold),
                           [this](float start, float up) { return start + up / Drop(1.0f); })),
      ratio_(AddHandle(*state.getParameter(id::kRatio),
                       [this](float start, float up) { return Ratio(start, up); })),
      knee_(*state.getParameter(id::kKnee), [this](float) { repaint(); }),
      sidechain_(*state.getParameter(id::kSidechain), [this](float) { repaint(); }),
      now_{kFloorDb, kFloorDb, 0.0f},
      silent_for_(kSilence) {
  setComponentID("scene");
  setTitle("The last five seconds of sound, and a moon on the curve that squashes it");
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

juce::Rectangle<float> Scene::Moon() const {
  const float squash = 1.0f - std::exp(-now_.reduction_db / 10.0f);
  const float width = kMoon * (1.0f + 0.7f * squash), height = kMoon * (1.0f - 0.55f * squash);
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
  DrawLevel(g, &Frame::heard_db, space_.veil);
  DrawLevel(g, &Frame::out_db, space_.mist);
  DrawNight(g);
  DrawScale(g);
  DrawHeard(g);
  DrawLine(g);
  DrawKey(g);
  DrawCurve(g);
  DrawTag(g);
  audio::look::Place(g, space_.nebula.Glass(), getLocalBounds());
}

// A pane of frosted glass for the curve and the numbers.
void Scene::DrawScale(juce::Graphics& g) const {
  const auto& theme = space_.nebula.theme();
  const auto curve = Curve();
  g.setColour(juce::Colours::white.withAlpha(0.72f));
  g.fillRect(
      getLocalBounds().toFloat().withLeft(History().getRight()).withBottom(Height(kFloorDb)));
  g.setFont(Letters());
  for (int db = 0; db > static_cast<int>(kFloorDb); db -= 12) {
    const float y = Height(static_cast<float>(db));
    g.setColour(juce::Colours::white.withAlpha(0.28f));
    g.fillRect(0.0f, y - 0.5f, History().getRight(), 1.0f);
    g.setColour(theme.ink.withAlpha(0.12f));
    g.fillRect(curve.withHeight(1.0f).withY(y - 0.5f));
    g.fillRect(curve.withWidth(1.0f).withX(curve.getBottom() - y + curve.getX() - 0.5f));
    g.setColour(theme.muted);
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

// Over everything, as the line is set against it.
void Scene::DrawHeard(juce::Graphics& g) const {
  const juce::Graphics::ScopedSaveState clip(g);
  g.reduceClipRegion(History().toNearestInt());
  const auto top = Top(&Frame::heard_db);
  g.setColour(juce::Colours::white.withAlpha(0.8f));
  g.strokePath(top, juce::PathStrokeType(5.0f, juce::PathStrokeType::curved));
  g.setColour(kHeard);
  g.strokePath(top, juce::PathStrokeType(2.5f, juce::PathStrokeType::curved));
}

void Scene::DrawNight(juce::Graphics& g) const {
  const auto area = History();
  const float each = area.getWidth() / static_cast<float>(past_.size());
  const auto down = [&](const Frame& frame) { return kDusk + Drop(frame.reduction_db); };
  juce::Path edge;
  edge.startNewSubPath(0.0f, down(past_.front()));
  for (size_t i = 0; i < past_.size(); ++i)
    edge.lineTo((static_cast<float>(i) + 0.5f) * each, down(past_[i]));
  edge.lineTo(area.getRight(), down(past_.back()));
  juce::Path night = edge.createPathWithRoundedCorners(2.0f * each);
  const auto horizon = night;
  night.lineTo(area.getRight(), 0.0f);
  night.lineTo(0.0f, 0.0f);
  night.closeSubPath();
  g.setColour(kNightfall);
  g.fillPath(night);
  // The stars stay where they are, and the night uncovers them.
  juce::Random random(3);
  for (int i = 0; i < 150; ++i) {
    const juce::Point<float> at(area.getWidth() * random.nextFloat(),
                                area.getHeight() * std::pow(random.nextFloat(), 1.5f));
    const float size = 0.8f + 1.4f * random.nextFloat(), bright = 0.4f + 0.6f * random.nextFloat();
    const auto frame = std::min(past_.size() - 1, static_cast<size_t>(at.x / each));
    if (at.y + 2.0f > down(past_[frame])) continue;
    g.setColour(juce::Colours::white.withAlpha(bright));
    g.fillEllipse(juce::Rectangle<float>(size, size).withCentre(at));
  }
  g.setColour(juce::Colour(0xffb9a7ff));
  g.strokePath(horizon, juce::PathStrokeType(1.5f));
}

// Blue, as is all that the player sets.
void Scene::DrawLine(juce::Graphics& g) const {
  const auto& theme = space_.nebula.theme();
  const auto line = Line();
  const auto blue = theme.blue.brighter(over() == &threshold_ ? 0.3f : 0.0f);
  g.setColour(juce::Colours::white);
  g.fillRect(line.expanded(0.0f, 0.5f));
  g.setColour(blue);
  g.fillRect(line.reduced(0.0f, 0.75f));
  const auto grip = juce::Rectangle<float>(3.0f * kGrid, 1.75f * kGrid)
                        .withCentre({line.getRight() - 3.0f * kGrid, line.getCentreY()});
  g.setColour(juce::Colours::white);
  g.fillRoundedRectangle(grip.expanded(1.5f), 0.875f * kGrid + 1.5f);
  g.setColour(blue);
  g.fillRoundedRectangle(grip, 0.875f * kGrid);
  g.setColour(juce::Colours::white);
  for (float y : {-2.0f, 2.0f})
    g.fillRect(juce::Rectangle<float>(10.0f, 1.5f).withCentre(grip.getCentre().translated(0, y)));
}

void Scene::DrawCurve(juce::Graphics& g) const {
  const auto& theme = space_.nebula.theme();
  const auto area = Curve();
  g.setColour(theme.ink.withAlpha(0.3f));  // As it would be, left alone.
  g.drawLine({area.getBottomLeft(), area.getTopRight()}, 1.0f);
  juce::Path curve;
  curve.startNewSubPath(At(kFloorDb));
  for (float db = kFloorDb + 0.5f; db <= 0.0f; db += 0.5f) curve.lineTo(At(db));
  juce::Path under = curve;
  under.lineTo(area.getBottomRight());
  under.lineTo(area.getBottomLeft());
  under.closeSubPath();
  g.setColour(theme.blue.withAlpha(0.1f));
  g.fillPath(under);
  g.setColour(theme.blue);
  g.strokePath(curve, juce::PathStrokeType(audio::look::kStroke, juce::PathStrokeType::curved));
  {
    const juce::Graphics::ScopedSaveState quality(g);
    g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
    g.setOpacity(1.0f);
    g.drawImage(moon_, Moon());
  }
  const auto bead = Bead();
  g.setColour(juce::Colours::white);
  g.fillEllipse(bead.expanded(2.0f));
  g.setColour(theme.blue.brighter(over() == &ratio_ ? 0.3f : 0.0f));
  g.fillEllipse(bead);
}

void Scene::DrawTag(juce::Graphics& g) const {
  const auto& theme = space_.nebula.theme();
  const auto tag = juce::Rectangle<float>(13.0f * kGrid, audio::ReductionTag::kHeight)
                       .withPosition(Curve().getPosition().translated(kGrid, -2.0f * kGrid));
  tag_.Draw(g, tag, theme.ink, theme.menu);
}

juce::Rectangle<float> Scene::HearsArea() const {
  return {4.0f * kGrid, Height(kFloorDb), 32.0f * kGrid, 3.0f * kGrid};
}

// What the colours are.
void Scene::DrawKey(juce::Graphics& g) const {
  const auto& theme = space_.nebula.theme();
  g.setColour(theme.menu.withAlpha(0.94f));
  g.fillRect(getLocalBounds().toFloat().withTop(Height(kFloorDb)));
  g.setFont(Letters());
  const auto hears = HearsArea();
  for (const auto& [area, words, colour] :
       {std::tuple(hears, Hears(), kHeard),
        std::tuple(hears.translated(hears.getWidth() + 4.0f * kGrid, 0.0f).withWidth(12.0f * kGrid),
                   juce::String("Comes out"), juce::Colours::white)}) {
    const auto dot = juce::Rectangle<float>(1.25f * kGrid, 1.25f * kGrid)
                         .withCentre({area.getX() - 1.25f * kGrid, area.getCentreY()});
    g.setColour(colour);
    g.fillEllipse(dot);
    g.setColour(theme.muted);
    g.drawEllipse(dot, 1.0f);
    g.setColour(theme.ink);
    g.drawText(words, area, juce::Justification::centredLeft, false);
  }
}

}  // namespace squish
