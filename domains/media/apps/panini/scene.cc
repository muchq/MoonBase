#include "domains/media/apps/panini/scene.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

#include "domains/media/apps/panini/food.h"
#include "domains/media/libs/audio/ui/look.h"

namespace panini {
namespace {

using audio::look::kGrid;

constexpr float kLowest = 20.0f, kHighest = 20000.0f;
constexpr float kFramesPerSecond = 30.0f;
constexpr float kSide = 5.0f * kGrid;    // Past each end of the cheese that counts, for the bread.
constexpr float kGround = 4.0f * kGrid;  // High.
constexpr float kReach = 30.0f;          // From the middle of one, for the mouse.

const juce::Colour kInk{0xff2b1a12};
const juce::Colour kIron{0xff3b3230};

float Q(float octaves) { return 0.5f / std::sinh(std::numbers::ln2_v<float> / 2.0f * octaves); }
float Octaves(float q) { return 2.0f / std::numbers::ln2_v<float> * std::asinh(0.5f / q); }

float ValueOf(const juce::RangedAudioParameter& parameter) {
  return parameter.convertFrom0to1(parameter.getValue());
}
float Within(const juce::RangedAudioParameter& parameter, float value) {
  const auto& range = parameter.getNormalisableRange();
  return std::clamp(value, range.start, range.end);
}

}  // namespace

Scene::Scene(juce::AudioProcessorValueTreeState& state, const audio::Recent& recent,
             audio::look::Backdrop& backdrop)
    : state_(state),
      reader_(state),
      recent_(recent),
      backdrop_(backdrop),
      settings_(reader_.Read()),
      sample_rate_(SampleRate()),
      curve_(settings_, sample_rate_) {
  setComponentID("scene");
  setTitle("On melted cheese: " + juce::String(kFoods[0].name) + ", " + kFoods[1].name + ", " +
           kFoods[2].name + " and " + kFoods[3].name);
  const auto refresh = [this](float) { Refresh(); };
  for (const auto& ids : kBands) {
    auto &freq = *state.getParameter(ids.freq), &gain = *state.getParameter(ids.gain),
         &width = *state.getParameter(ids.width);
    bands_.push_back(std::unique_ptr<Band>(
        new Band{freq, gain, width, {freq, refresh}, {gain, refresh}, {width, refresh}}));
    for (const char* id : {ids.shape, ids.on})
      if (id != nullptr)
        others_.push_back(
            std::make_unique<juce::ParameterAttachment>(*state.getParameter(id), refresh));
  }
  startTimerHz(static_cast<int>(kFramesPerSecond));
}

Scene::~Scene() { LetGo(); }

void Scene::LetGo() {
  if (!drag_) return;
  Band& band = *bands_[*over_];
  band.set_freq.endGesture();
  (IsCut(drag_->shape) ? band.set_width : band.set_gain).endGesture();
  drag_.reset();
}

float Scene::SampleRate() const {
  const double rate = state_.processor.getSampleRate();
  return rate > 0.0 ? static_cast<float>(rate) : 48000.0f;
}

void Scene::Refresh() {
  const auto settings = reader_.Read();
  const float rate = SampleRate();
  if (settings == settings_ && rate == sample_rate_) return;
  settings_ = settings;
  sample_rate_ = rate;
  curve_ = {settings, rate};
  cheese_.clear();
  repaint();
}

void Scene::timerCallback() {
  Refresh();
  bool moved = spectrum_.Update(recent_, sample_rate_, 1.0f / kFramesPerSecond);
  for (size_t i = 0; i < songs_.size(); ++i) {
    const auto point = std::lround(12.0f * std::log2(settings_.bands[i].hz / kLowest));
    const float db = spectrum_.db()[static_cast<size_t>(point)];
    const float song = std::clamp((db + 54.0f) / 30.0f, 0.0f, 1.0f);
    moved |= std::exchange(songs_[i], song) != song;
  }
  if (moved) repaint();
}

float Scene::X(float hz) const {
  return kSide + (static_cast<float>(getWidth()) - 2.0f * kSide) * std::log(hz / kLowest) /
                     std::log(kHighest / kLowest);
}

float Scene::Hz(float x) const {
  return kLowest * std::pow(kHighest / kLowest,
                            (x - kSide) / (static_cast<float>(getWidth()) - 2.0f * kSide));
}

float Scene::Y(float db) const {
  return juce::jmap(db, kMostDb, -kMostDb, kFood + kGrid,
                    static_cast<float>(getHeight()) - kGround - kGrid);
}

float Scene::FlameY(float db) const {
  return juce::jmap(db, audio::Spectrum::kFloorDb, 0.0f,
                    static_cast<float>(getHeight()) - kGround + 2.0f, 6.0f * kGrid);
}

juce::Point<float> Scene::Foot(size_t band) const {
  const float hz = settings_.bands[band].hz;
  return {X(hz), Y(std::clamp(CheeseDb(hz), -kMostDb, kMostDb))};
}

std::optional<size_t> Scene::Under(juce::Point<float> at) const {
  std::optional<size_t> nearest;
  float least = kReach;
  // The last is drawn on top.
  for (size_t i = bands_.size(); i-- > 0;) {
    const float away = Foot(i).translated(0.0f, -kFood / 2.0f).getDistanceFrom(at);
    if (away < least) nearest = i, least = away;
  }
  return nearest;
}

bool Scene::hitTest(int x, int y) {
  return drag_ || Under(juce::Point<int>(x, y).toFloat()).has_value();
}

void Scene::Tell() {
  setMouseCursor(over_ ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
  repaint();
  if (!over_) return on_hint({});
  const auto dot = juce::String(juce::CharPointer_UTF8(" \u00b7 "));
  const Band& band = *bands_[*over_];
  auto text = kBands[*over_].name + juce::String(" ") + band.freq.getCurrentValueAsText();
  if (!IsCut(settings_.bands[*over_].shape)) text << dot << band.gain.getCurrentValueAsText();
  on_hint(text + dot + band.width.getCurrentValueAsText() + dot + "scroll to widen" + dot +
          "double-click to reset");
}

// A second finger can do any of these while the first one drags.
void Scene::mouseMove(const juce::MouseEvent& event) {
  if (drag_) return;
  over_ = Under(event.position);
  Tell();
}

void Scene::mouseExit(const juce::MouseEvent&) {
  if (drag_) return;
  over_.reset();
  Tell();
}

void Scene::mouseDown(const juce::MouseEvent& event) {
  if (drag_) return;
  over_ = Under(event.position);
  if (!over_) return;
  Band& band = *bands_[*over_];
  const auto shape = settings_.bands[*over_].shape;
  drag_ = {.hz = ValueOf(band.freq),
           .height_db = IsCut(shape) ? juce::Decibels::gainToDecibels(Q(ValueOf(band.width)))
                                     : ValueOf(band.gain),
           .shape = shape};
  band.set_freq.beginGesture();
  (IsCut(shape) ? band.set_width : band.set_gain).beginGesture();
}

void Scene::mouseDrag(const juce::MouseEvent& event) {
  if (!drag_) return;
  Band& band = *bands_[*over_];
  const auto moved = event.position - event.mouseDownPosition;
  band.set_freq.setValueAsPartOfGesture(
      Within(band.freq, drag_->hz * Hz(kSide + moved.x) / kLowest));
  // So that one by itself stays under the mouse.
  const float up = moved.y / (Y(1.0f) - Y(0.0f));
  if (IsCut(drag_->shape)) {
    band.set_width.setValueAsPartOfGesture(Within(
        band.width, Octaves(juce::Decibels::decibelsToGain(drag_->height_db + up, -200.0f))));
  } else {
    // A shelf is half way up at its frequency.
    band.set_gain.setValueAsPartOfGesture(
        Within(band.gain,
               drag_->height_db + (drag_->shape == audio::BandShape::kBell ? 1.0f : 2.0f) * up));
  }
  Tell();
}

void Scene::mouseUp(const juce::MouseEvent& event) {
  if (!drag_) return;
  LetGo();
  mouseMove(event);
}

void Scene::mouseDoubleClick(const juce::MouseEvent& event) {
  const auto band = Under(event.position);
  if (!band) return;
  const auto reset = [](juce::RangedAudioParameter& parameter, juce::ParameterAttachment& set) {
    set.setValueAsCompleteGesture(parameter.convertFrom0to1(parameter.getDefaultValue()));
  };
  reset(bands_[*band]->freq, bands_[*band]->set_freq);
  reset(bands_[*band]->gain, bands_[*band]->set_gain);
  reset(bands_[*band]->width, bands_[*band]->set_width);
}

void Scene::mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel) {
  if (drag_ || wheel.isInertial) return;
  over_ = Under(event.position);
  if (over_ && wheel.deltaY != 0.0f) {
    Band& band = *bands_[*over_];
    const float up = wheel.isReversed ? -wheel.deltaY : wheel.deltaY;
    band.set_width.setValueAsCompleteGesture(
        Within(band.width, ValueOf(band.width) * std::exp2(std::clamp(up, -1.0f, 1.0f))));
  }
  Tell();
}

juce::Path Scene::Cheese() {
  if (!cheese_.isEmpty()) return cheese_;
  const auto width = static_cast<float>(getWidth());
  const auto at = [&](float x) {
    const float hz = std::clamp(Hz(x), kLowest, kHighest);
    return Y(std::clamp(CheeseDb(hz), -2.0f * kMostDb, 2.0f * kMostDb));
  };
  cheese_.startNewSubPath(0.0f, at(0.0f));
  for (float x = 1.0f; x <= width; ++x) cheese_.lineTo(x, at(x));
  return cheese_;
}

void Scene::paint(juce::Graphics& g) {
  const auto area = getLocalBounds().toFloat();
  // The heat of the press.
  const juce::Point<float> middle(0.5f * area.getWidth(), area.getBottom() - kGround);
  g.setGradientFill({juce::Colour(0x90ffd9a0), middle, juce::Colour(0x00ffd9a0),
                     middle.translated(0.0f, -0.7f * area.getHeight()), true});
  g.fillRect(area);
  DrawFlames(g);
  DrawScale(g);
  if (over_) DrawReach(g, *over_);
  DrawBreads(g);
  DrawCheese(g, Cheese(), 6.5f);
  for (size_t i = 0; i < bands_.size(); ++i) {
    const auto& band = settings_.bands[i];
    DrawFood(g, i, Foot(i).translated(0.0f, -1.5f), kFood,
             {.wide = std::clamp(1.0f + 0.22f * std::log2(band.octaves), 0.45f, 1.45f),
              .sing = songs_[i],
              .look = X(band.hz) > area.getCentreX() ? -1.0f : 1.0f,
              .asleep = !band.on});
  }
  audio::look::Place(g, backdrop_.Glass(), getLocalBounds());
}

// The spectrum, and the ridges of the press in front of it.
void Scene::DrawFlames(juce::Graphics& g) const {
  const auto width = static_cast<float>(getWidth()), height = static_cast<float>(getHeight());
  const float ground = height - kGround;
  // Worn down, as the lowest notes come in steps.
  auto levels = spectrum_.db();
  for (int pass = 0; pass < 3; ++pass)
    for (size_t i = 1; i + 1 < levels.size(); ++i)
      levels[i] = 0.25f * (levels[i - 1] + levels[i + 1]) + 0.5f * levels[i];
  const auto top = [&](size_t i) {
    return juce::Point<float>(X(audio::Spectrum::Hz(i)), FlameY(std::min(levels[i], 0.0f)));
  };
  juce::Path flames;
  flames.startNewSubPath(0.0f, height);
  flames.lineTo(0.0f, top(0).y);
  for (size_t i = 0; i + 1 < levels.size(); ++i)
    flames.quadraticTo(top(i), (top(i) + top(i + 1)) / 2.0f);
  flames.lineTo(width, top(levels.size() - 1).y);
  flames.lineTo(width, height);
  flames.closeSubPath();
  g.setGradientFill(juce::ColourGradient::vertical(juce::Colour(0x70ffb030), FlameY(0.0f),
                                                   juce::Colour(0xb0f0512a), ground));
  g.fillPath(flames);
  g.setColour(juce::Colour(0xb0d9481c));
  g.strokePath(flames, juce::PathStrokeType(1.2f));
  g.setGradientFill(
      juce::ColourGradient::vertical(kIron.brighter(0.2f), ground, kIron.darker(0.4f), height));
  g.fillRect(0.0f, ground, width, kGround);
  g.setColour(kIron.brighter(0.6f));
  g.fillRect(0.0f, ground, width, 2.0f);
}

void Scene::DrawScale(juce::Graphics& g) const {
  const auto width = static_cast<float>(getWidth()), height = static_cast<float>(getHeight());
  g.setFont(audio::look::Type());
  for (int db = -18; db <= 18; db += 6) {
    const float y = Y(static_cast<float>(db));
    g.setColour(kInk.withAlpha(db == 0 ? 0.3f : 0.1f));
    g.fillRect(kSide, y - 0.5f, width - 2.0f * kSide, 1.0f);
  }
  for (const auto& [hz, text] : {std::pair{50.0f, "50"},
                                 {100.0f, "100"},
                                 {200.0f, "200"},
                                 {500.0f, "500"},
                                 {1000.0f, "1k"},
                                 {2000.0f, "2k"},
                                 {5000.0f, "5k"},
                                 {10000.0f, "10k"}}) {
    const float x = X(hz);
    g.setColour(kInk.withAlpha(0.1f));
    g.fillRect(x - 0.5f, Y(kMostDb), 1.0f, height - kGround - Y(kMostDb));
    g.setColour(juce::Colour(0xfffbeedb));
    g.drawText(
        text,
        juce::Rectangle<float>(6.0f * kGrid, 2.0f * kGrid).withCentre({x, height - kGround / 2.0f}),
        juce::Justification::centred, false);
  }
}

// A half at each end, and the levels beside it, above their lines so the cheese is clear of them.
void Scene::DrawBreads(juce::Graphics& g) const {
  const auto width = static_cast<float>(getWidth()), height = static_cast<float>(getHeight());
  for (bool left : {true, false})
    DrawBread(g,
              {left ? -0.5f * kGrid : width - 1.5f * kGrid, 3.0f * kGrid, 2.0f * kGrid,
               height - 3.0f * kGrid - kGround},
              left);
  g.setColour(kInk.withAlpha(0.85f));
  g.setFont(audio::look::Type());
  for (int db = -18; db <= 18; db += 6)
    g.drawText((db > 0 ? "+" : "") + juce::String(db),
               juce::Rectangle<float>(3.25f * kGrid, 2.0f * kGrid)
                   .withPosition(1.6f * kGrid, Y(static_cast<float>(db)) - 2.0f * kGrid),
               juce::Justification::centredRight, false);
}

// What this band does by itself.
void Scene::DrawReach(juce::Graphics& g, size_t band) const {
  const float right = static_cast<float>(getWidth()) - kSide;
  juce::Path reach;
  reach.startNewSubPath(kSide, Y(0.0f));
  for (float x = kSide; x <= right; x += 2.0f)
    reach.lineTo(x, Y(std::clamp(curve_.Db(band, Hz(x)), -1.5f * kMostDb, 1.5f * kMostDb)));
  reach.lineTo(right, Y(0.0f));
  reach.closeSubPath();
  g.setColour(kFoods[band].colour.withAlpha(0.45f));
  g.fillPath(reach);
}

}  // namespace panini
