#include "domains/media/apps/quokka/scene.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <tuple>

#include "domains/media/apps/quokka/parameters.h"
#include "domains/media/libs/audio/ui/look.h"

namespace quokka {
namespace {

using audio::look::kGrid;

constexpr float kFloorDb = -36.0f;  // On the ground.
constexpr float kFramesPerSecond = 30.0f;
constexpr float kFallDb = 24.0f / kFramesPerSecond;  // A frame.
constexpr float kBeamDepth = 2.0f * kGrid;
constexpr float kSmallest = 6.0f * kGrid;  // A quokka that hears nothing.
constexpr float kShape = 0.74f;            // Its width for its height, left alone.
constexpr float kTagWidth = 12.0f * kGrid;

const juce::Colour kInk{0xff2b1d12};
const juce::Colour kFur{0xff9c7046};
const juce::Colour kDarkFur{0xff7a5433};
const juce::Colour kPaleFur{0xffdcbb92};
const juce::Colour kPink{0xffe58f85};
const juce::Colour kTimber{0xff8d6a4a};
const juce::Colour kPaint{0xff1d4f3c};  // The sign's.
const juce::Colour kLetters{0xfffbf1dc};

float ToDb(float gain) {
  return std::max(kFloorDb, juce::Decibels::gainToDecibels(gain, kFloorDb));
}

juce::Font Letters(float height) { return audio::look::Type().withPointHeight(height); }

// Keeps the most of what is written until it is read.
void Raise(std::atomic<float>& most, float value) {
  if (value > most.load(std::memory_order_relaxed)) most.store(value, std::memory_order_relaxed);
}

}  // namespace

void Meter::Add(const audio::LimiterLevels& levels) {
  Raise(out_, levels.out);
  Raise(reduction_db_, levels.reduction_db);
}

audio::LimiterLevels Meter::Take() { return {out_.exchange(0.0f), reduction_db_.exchange(0.0f)}; }

Scene::Scene(juce::AudioProcessorValueTreeState& state, Meter& meter,
             audio::look::Backdrop& backdrop)
    : meter_(meter),
      backdrop_(backdrop),
      threshold_{*state.getParameter(id::kThreshold),
                 {*state.getParameter(id::kThreshold), [this](float) { repaint(); }},
                 -1.0f},
      ceiling_{*state.getParameter(id::kCeiling),
               {*state.getParameter(id::kCeiling), [this](float) { repaint(); }},
               1.0f},
      out_db_(kFloorDb) {
  setComponentID("scene");
  auto& random = juce::Random::getSystemRandom();
  Say(kQuotes[static_cast<size_t>(random.nextInt(static_cast<int>(kQuotes.size())))]);
  meter_.Take();  // From before anyone looked.
  startTimerHz(static_cast<int>(kFramesPerSecond));
}

void Scene::Say(const Quote& quote) {
  quote_ = juce::StringArray::fromLines(quote.words);
  who_ = quote.who;
  setTitle("A quokka under a beam, by a sign: " + quote_.joinIntoString(" ") + " " + who_);
  repaint();
}

juce::Font Scene::SignLetters() { return Letters(14.5f); }

Scene::~Scene() {
  if (start_) over_->attachment.endGesture();
}

void Scene::timerCallback() {
  const audio::LimiterLevels levels = meter_.Take();
  const auto still = std::tuple(out_db_, reduction_db_, worst_db_, past_);
  out_db_ = std::max(ToDb(levels.out), out_db_ - kFallDb);
  reduction_db_ = std::max(levels.reduction_db, reduction_db_ - kFallDb);
  if (levels.reduction_db >= worst_db_ || --worst_for_ <= 0) {
    worst_db_ = levels.reduction_db;
    worst_for_ = static_cast<int>(1.5f * kFramesPerSecond);
  }
  std::shift_left(past_.begin(), past_.end(), 1);
  past_.back() = levels.reduction_db;
  if (still != std::tuple(out_db_, reduction_db_, worst_db_, past_)) repaint();
}

float Scene::Height(float db) const {
  const auto ground = static_cast<float>(getHeight()) - 2.0f * kGrid;
  return juce::jmap(db, 0.0f, kFloorDb, 4.0f * kGrid, ground);
}

float Scene::Drop(float db) const { return Height(-db) - Height(0.0f); }

juce::Rectangle<float> Scene::Beam() const {
  const float under = Height(ceiling_.parameter.convertFrom0to1(ceiling_.parameter.getValue()));
  return {0.0f, under - kBeamDepth, static_cast<float>(getWidth()), kBeamDepth};
}

juce::Rectangle<float> Scene::Quokka() const {
  const float ground = Height(kFloorDb);
  const float top = std::max(Beam().getBottom(), std::min(Height(out_db_), ground - kSmallest));
  const float height = ground - top;
  // As wide as if it had the height it wants.
  const float width = kShape * (height + Drop(reduction_db_));
  return {0.57f * static_cast<float>(getWidth()) - width / 2.0f, top, width, height};
}

Scene::Handle* Scene::Under(juce::Point<float> at) {
  if (Beam().expanded(0.0f, kGrid / 2.0f).contains(at)) return &ceiling_;
  return Quokka().contains(at) ? &threshold_ : nullptr;
}

bool Scene::hitTest(int x, int y) {
  return start_ || Under(juce::Point<int>(x, y).toFloat()) != nullptr;
}

void Scene::Tell() {
  setMouseCursor(over_ == nullptr ? juce::MouseCursor::NormalCursor
                                  : juce::MouseCursor::UpDownResizeCursor);
  if (over_ == nullptr) return on_hint({});
  on_hint(over_->parameter.getName(32) + " " + over_->parameter.getCurrentValueAsText() +
          juce::String(juce::CharPointer_UTF8(" \u00b7 drag \u2195 \u00b7 double-click to reset")));
}

// A second finger can do any of these three while the first one drags.
void Scene::mouseMove(const juce::MouseEvent& event) {
  if (start_) return;
  over_ = Under(event.position);
  Tell();
}

void Scene::mouseExit(const juce::MouseEvent&) {
  if (start_) return;
  over_ = nullptr;
  Tell();
}

void Scene::mouseDown(const juce::MouseEvent& event) {
  if (start_) return;
  over_ = Under(event.position);
  if (over_ == nullptr) return;
  start_ = over_->parameter.convertFrom0to1(over_->parameter.getValue());
  over_->attachment.beginGesture();
}

void Scene::mouseDrag(const juce::MouseEvent& event) {
  if (!start_) return;
  const float up = static_cast<float>(-event.getDistanceFromDragStartY()) / Drop(1.0f);
  const auto& range = over_->parameter.getNormalisableRange();
  over_->attachment.setValueAsPartOfGesture(
      std::clamp(*start_ + over_->direction * up, range.start, range.end));
  Tell();
}

void Scene::mouseUp(const juce::MouseEvent& event) {
  if (!start_) return;
  over_->attachment.endGesture();
  start_.reset();
  mouseMove(event);
}

void Scene::mouseDoubleClick(const juce::MouseEvent& event) {
  if (Handle* const handle = Under(event.position))
    handle->attachment.setValueAsCompleteGesture(
        handle->parameter.convertFrom0to1(handle->parameter.getDefaultValue()));
}

void Scene::paint(juce::Graphics& g) {
  DrawShore(g);
  DrawScale(g);
  DrawCreeper(g);
  DrawBeam(g);
  DrawTag(g);
  DrawSign(g);
  const auto quokka = Quokka();
  g.setColour(kInk.withAlpha(0.22f));  // Its shadow.
  g.fillEllipse(quokka.getProportion(juce::Rectangle<float>(0.05f, 0.945f, 0.9f, 0.07f)));
  DrawQuokka(g, quokka, reduction_db_);
  audio::look::Place(g, backdrop_.Glass(), getLocalBounds());
}

// The beach, with the sea behind it, and scrub either side.
void Scene::DrawShore(juce::Graphics& g) const {
  const auto width = static_cast<float>(getWidth()), height = static_cast<float>(getHeight());
  const float shore = Height(kFloorDb) - 2.5f * kGrid;
  juce::Path sand;
  sand.startNewSubPath(0.0f, height);
  sand.lineTo(0.0f, shore);
  sand.cubicTo(0.3f * width, shore - 8.0f, 0.6f * width, shore + 10.0f, width, shore - 4.0f);
  sand.lineTo(width, height);
  sand.closeSubPath();
  g.setColour(juce::Colours::white.withAlpha(0.7f));  // Foam.
  g.strokePath(sand, juce::PathStrokeType(5.0f));
  g.setGradientFill(juce::ColourGradient::vertical(juce::Colour(0xfffbeccb), shore,
                                                   juce::Colour(0xffe6c98f), height));
  g.fillPath(sand);
  for (float x : {0.40f, 0.86f, 0.93f}) {
    const juce::Point<float> root(x * width, Height(kFloorDb) + 4.0f);
    for (int blade = -3; blade <= 3; ++blade) {
      const auto lean = static_cast<float>(blade);
      juce::Path grass;
      grass.startNewSubPath(root.translated(lean - 1.5f, 0.0f));
      grass.quadraticTo(root.translated(lean, -12.0f),
                        root.translated(5.0f * lean, -24.0f + 2.0f * std::abs(lean)));
      grass.quadraticTo(root.translated(lean + 2.0f, -10.0f), root.translated(lean + 1.5f, 0.0f));
      g.setColour(juce::Colour(blade % 2 == 0 ? 0xff6f9a4c : 0xff4f8245));
      g.fillPath(grass);
    }
  }
}

void Scene::DrawScale(juce::Graphics& g) const {
  const auto width = static_cast<float>(getWidth());
  g.setFont(audio::look::Type());
  for (int db = -6; db > static_cast<int>(kFloorDb); db -= 6) {
    const float y = Height(static_cast<float>(db));
    g.setColour(kInk.withAlpha(0.14f));
    g.fillRect(0.0f, y - 0.5f, width - 4.5f * kGrid, 1.0f);
    if (y < Tag().getBottom() + kGrid) continue;  // It would only show in part.
    g.setColour(kInk.withAlpha(0.8f));
    g.drawText(
        juce::String(db),
        juce::Rectangle<float>(3.0f * kGrid, 2.0f * kGrid).withCentre({width - 2.5f * kGrid, y}),
        juce::Justification::centredRight, false);
  }
}

void Scene::DrawCreeper(juce::Graphics& g) const {
  const float under = Beam().getBottom();
  const float width = static_cast<float>(getWidth()) - kTagWidth;
  const float each = width / static_cast<float>(past_.size());
  juce::Path creeper;
  creeper.startNewSubPath(0.0f, under - 1.0f);
  for (size_t i = 0; i < past_.size(); ++i) {
    const float hang = Drop(past_[i]);
    creeper.lineTo((static_cast<float>(i) + 0.5f) * each, under + hang);
  }
  creeper.lineTo(width, under - 1.0f);
  creeper.closeSubPath();
  g.setGradientFill(juce::ColourGradient::vertical(juce::Colour(0xff123d25), under,
                                                   juce::Colour(0xff2f7a3c), under + 90.0f));
  g.fillPath(creeper);
  // Pale around the outside, to stand out from the sky and the sea.
  g.setColour(kLetters);
  g.strokePath(creeper, juce::PathStrokeType(2.5f));
  // Leaves along its edge, which stay with it as it grows.
  g.setColour(juce::Colour(0xff4f8f45));
  for (size_t i = 0; i < past_.size(); i += 3) {
    const float hang = Drop(past_[i]);
    if (hang < 2.0f) continue;
    const juce::Point<float> at((static_cast<float>(i) + 0.5f) * each, under + hang);
    juce::Path leaf;
    leaf.addEllipse(-5.0f, -3.0f, 10.0f, 6.0f);
    g.fillPath(leaf, juce::AffineTransform::rotation(i % 2 == 0 ? 0.7f : -0.7f)
                         .translated(at.translated(0.0f, -2.0f)));
  }
}

void Scene::DrawBeam(juce::Graphics& g) const {
  const auto beam = Beam();
  g.setColour(kInk.withAlpha(0.18f));  // Its shadow.
  g.fillRect(beam.translated(0.0f, 4.0f));
  g.setGradientFill(juce::ColourGradient::vertical(kTimber.brighter(0.35f), beam.getY(),
                                                   kTimber.darker(0.25f), beam.getBottom()));
  g.fillRect(beam);
  g.setColour(kInk.withAlpha(0.22f));  // The grain.
  for (int line = 0; line < 3; ++line) {
    juce::Path grain;
    const float y = beam.getY() + 4.0f + 4.0f * static_cast<float>(line);
    grain.startNewSubPath(0.0f, y);
    for (float x = 0.0f; x <= beam.getWidth(); x += 8.0f)
      grain.lineTo(x, y + std::sin(x / 31.0f + 2.0f * static_cast<float>(line)));
    g.strokePath(grain, juce::PathStrokeType(0.8f));
  }
  g.setColour(kLetters.withAlpha(over_ == &ceiling_ ? 0.9f : 0.35f));
  g.fillRect(beam.withHeight(1.0f));
}

juce::String Scene::Reduction() const {
  return (worst_db_ < 0.05f ? "0.0" : "-" + juce::String(worst_db_, 1)) + " dB";
}

juce::Rectangle<float> Scene::Tag() const {
  const auto beam = Beam();
  return juce::Rectangle<float>(11.0f * kGrid, 5.0f * kGrid)
      .withCentre({beam.getRight() - kTagWidth / 2.0f, beam.getBottom() + 36.0f});
}

// How much it was turned down, on a tag that hangs from the beam.
void Scene::DrawTag(juce::Graphics& g) const {
  const auto beam = Beam(), tag = Tag();
  g.setColour(kInk);
  g.drawLine(tag.getCentreX(), beam.getBottom() - 4.0f, tag.getCentreX(), tag.getY(), 1.5f);
  g.setColour(kLetters);
  g.fillRoundedRectangle(tag, 4.0f);
  g.setColour(kInk.withAlpha(0.35f));
  g.drawRoundedRectangle(tag, 4.0f, 1.0f);
  g.setColour(kInk);
  auto text = tag.reduced(0.0f, 4.0f);
  g.setFont(Letters(11.0f));
  g.drawText("Gain reduction", text.removeFromTop(1.75f * kGrid), juce::Justification::centred,
             false);
  g.setFont(audio::look::Type());
  g.drawText(Reduction(), text, juce::Justification::centred, false);
}

void DrawQuokka(juce::Graphics& g, juce::Rectangle<float> area, float reduction_db, bool blink) {
  // Drawn on a square of 100, and stretched to fit.
  const auto place =
      juce::AffineTransform::scale(area.getWidth() / 100.0f, area.getHeight() / 100.0f)
          .translated(area.getPosition());
  const auto blob = [&](juce::Colour colour, float x, float y, float wide, float tall,
                        float turn = 0.0f) {
    juce::Path path;
    path.addEllipse(-wide / 2.0f, -tall / 2.0f, wide, tall);
    path.applyTransform(juce::AffineTransform::rotation(turn).translated(x, y).followedBy(place));
    g.setColour(colour);
    g.fillPath(path);
  };
  const auto both = [&](juce::Colour colour, float out, float y, float wide, float tall,
                        float turn = 0.0f) {
    blob(colour, 50.0f - out, y, wide, tall, turn);
    blob(colour, 50.0f + out, y, wide, tall, -turn);
  };
  const auto line = [&](std::initializer_list<juce::Point<float>> points, juce::Colour colour,
                        float thick) {
    juce::Path path;
    const auto* const p = points.begin();
    path.startNewSubPath(p[0]);
    path.quadraticTo(p[1], p[2]);
    juce::Path stroke;
    juce::PathStrokeType(thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)
        .createStrokedPath(stroke, path);
    g.setColour(colour);
    g.fillPath(stroke, place);
  };

  line({{70.0f, 90.0f}, {100.0f, 99.0f}, {97.0f, 78.0f}}, kDarkFur, 5.0f);
  both(kDarkFur, 24.0f, 95.0f, 30.0f, 9.0f, 0.1f);
  // A pear, with no neck to speak of.
  blob(kFur, 50.0f, 70.0f, 84.0f, 56.0f);
  blob(kFur, 50.0f, 52.0f, 68.0f, 40.0f);
  blob(kPaleFur, 50.0f, 77.0f, 48.0f, 38.0f);
  both(kDarkFur, 8.0f, 66.0f, 10.0f, 19.0f, 0.6f);
  both(kDarkFur, 23.0f, 9.5f, 21.0f, 19.0f, -0.3f);
  both(kPink.interpolatedWith(kDarkFur, 0.35f), 23.0f, 10.5f, 12.0f, 11.0f, -0.3f);
  blob(kFur, 50.0f, 31.0f, 70.0f, 48.0f);
  blob(kPaleFur, 50.0f, 41.0f, 40.0f, 27.0f);

  // It minds a squash, but never stops smiling.
  const float squash = std::min(1.0f, reduction_db / 12.0f);
  both(kPink.withAlpha(0.25f + 0.6f * squash), 26.0f, 39.0f, 13.0f, 8.0f);
  if (reduction_db > 6.0f) {
    for (float side : {-1.0f, 1.0f})
      for (float up : {-4.0f, 4.0f})
        line({{50.0f + side * 24.0f, 25.0f + up},
              {50.0f + side * 20.0f, 25.0f + up / 2.0f},
              {50.0f + side * 16.0f, 25.0f}},
             kInk, 2.4f);
  } else if (blink) {
    for (float side : {-1.0f, 1.0f})
      line({{50.0f + side * 25.0f, 25.0f},
            {50.0f + side * 20.0f, 28.0f},
            {50.0f + side * 15.0f, 25.0f}},
           kInk, 2.4f);
  } else {
    both(kInk, 20.0f, 25.0f, 10.0f, 11.0f);
    for (float x : {28.5f, 68.5f}) blob(juce::Colours::white, x, 22.5f, 3.6f, 3.6f);
  }
  blob(kInk, 50.0f, 34.0f, 15.0f, 8.5f);
  line({{50.0f, 38.0f}, {50.0f, 40.0f}, {50.0f, 43.0f}}, kInk, 1.6f);
  line({{36.0f, 41.0f}, {50.0f, 55.0f}, {64.0f, 41.0f}}, kInk, 2.4f);
}

void Scene::DrawSign(juce::Graphics& g) const {
  const float ground = Height(kFloorDb);
  const juce::Rectangle<float> plate(2.0f * kGrid, ground - 14.0f * kGrid, 20.0f * kGrid,
                                     11.0f * kGrid);
  for (float x : {plate.getX() + 2.0f * kGrid, plate.getRight() - 3.0f * kGrid}) {
    const juce::Rectangle<float> post(x, plate.getY(), kGrid, ground - plate.getY() + 4.0f);
    g.setGradientFill(juce::ColourGradient::horizontal(kTimber.brighter(0.3f), x,
                                                       kTimber.darker(0.4f), post.getRight()));
    g.fillRect(post);
  }
  g.setColour(kInk.withAlpha(0.25f));
  g.fillRoundedRectangle(plate.translated(2.0f, 3.0f), 6.0f);
  g.setGradientFill(juce::ColourGradient::vertical(kPaint.brighter(0.15f), kPaint, plate));
  g.fillRoundedRectangle(plate, 6.0f);
  g.setColour(kLetters);
  g.drawRoundedRectangle(plate.reduced(4.0f), 4.0f, 1.0f);
  for (float x : {plate.getX() + 10.0f, plate.getRight() - 10.0f})
    for (float y : {plate.getY() + 10.0f, plate.getBottom() - 10.0f})
      g.fillEllipse(juce::Rectangle<float>(4.0f, 4.0f).withCentre({x, y}));

  auto text = plate.withSizeKeepingCentre(kSignText, plate.getHeight() - 2.0f * kGrid);
  constexpr float kLine = 17.0f;
  g.setFont(Letters(11.0f));
  g.drawText(who_, text.removeFromBottom(kLine).withTrimmedRight(kGrid),  // Clear of a bolt.
             juce::Justification::centredRight, false);
  g.setFont(SignLetters());
  text = text.withSizeKeepingCentre(kSignText, kLine * static_cast<float>(quote_.size()));
  for (const auto& line : quote_)
    g.drawText(line, text.removeFromTop(kLine), juce::Justification::centredLeft, false);
}

}  // namespace quokka
