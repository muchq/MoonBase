#include "domains/media/apps/galah/scene.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

#include "domains/media/apps/galah/bird.h"
#include "domains/media/libs/audio/ui/look.h"

namespace galah {
namespace {

using audio::look::kGrid;

constexpr float kLowest = 20.0f, kHighest = 20000.0f;
constexpr float kFramesPerSecond = 30.0f;
constexpr float kSide = 5.0f * kGrid;    // Past each end of the wire that counts, for a pole.
constexpr float kGround = 4.0f * kGrid;  // High.
constexpr float kReach = 30.0f;          // From a bird's middle, for the mouse.

const juce::Colour kInk{0xff2a1626};
const juce::Colour kEarth{0xffa8452c};
const juce::Colour kHills{0xff6b3a78};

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
  setTitle("Four birds on a wire: " + juce::String(kBirds[0].name) + ", " + kBirds[1].name + ", " +
           kBirds[2].name + " and " + kBirds[3].name);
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
  wire_.clear();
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
  return juce::jmap(db, kMostDb, -kMostDb, kBird + kGrid,
                    static_cast<float>(getHeight()) - kGround - kGrid);
}

float Scene::HillY(float db) const {
  return juce::jmap(db, audio::Spectrum::kFloorDb, 0.0f,
                    static_cast<float>(getHeight()) - kGround + 2.0f, 6.0f * kGrid);
}

juce::Point<float> Scene::Feet(size_t band) const {
  const float hz = settings_.bands[band].hz;
  return {X(hz), Y(std::clamp(WireDb(hz), -kMostDb, kMostDb))};
}

std::optional<size_t> Scene::Under(juce::Point<float> at) const {
  std::optional<size_t> nearest;
  float least = kReach;
  // The last is drawn on top.
  for (size_t i = bands_.size(); i-- > 0;) {
    const float away = Feet(i).translated(0.0f, -kBird / 2.0f).getDistanceFrom(at);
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
  // So that a bird by itself stays under the mouse.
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

juce::Path Scene::Wire() {
  if (!wire_.isEmpty()) return wire_;
  const auto width = static_cast<float>(getWidth());
  const auto at = [&](float x) {
    const float hz = std::clamp(Hz(x), kLowest, kHighest);
    return Y(std::clamp(WireDb(hz), -2.0f * kMostDb, 2.0f * kMostDb));
  };
  wire_.startNewSubPath(0.0f, at(0.0f));
  for (float x = 1.0f; x <= width; ++x) wire_.lineTo(x, at(x));
  return wire_;
}

void Scene::paint(juce::Graphics& g) {
  const auto area = getLocalBounds().toFloat();
  // A low sun.
  const juce::Point<float> sun(0.5f * area.getWidth(), area.getBottom() - kGround - 6.0f);
  g.setGradientFill({juce::Colour(0xb0fff2b8), sun, juce::Colour(0x00ffd98a),
                     sun.translated(0.0f, -0.6f * area.getHeight()), true});
  g.fillRect(area);
  g.setColour(juce::Colour(0xfffff3c4));
  g.fillEllipse(juce::Rectangle(72.0f, 72.0f).withCentre(sun));
  DrawHills(g);
  DrawScale(g);
  if (over_) DrawReach(g, *over_);
  DrawPoles(g);
  const auto wire = Wire();
  g.setColour(juce::Colours::white.withAlpha(0.55f));  // Lit from above.
  g.strokePath(wire, juce::PathStrokeType(2.5f), juce::AffineTransform::translation(0.0f, -1.2f));
  g.setColour(kInk);
  g.strokePath(wire, juce::PathStrokeType(2.5f));
  for (size_t i = 0; i < bands_.size(); ++i) {
    const auto& band = settings_.bands[i];
    DrawBird(g, kBirds[i], Feet(i), kBird,
             {.wide = std::clamp(1.0f + 0.22f * std::log2(band.octaves), 0.45f, 1.45f),
              .sing = band.on ? songs_[i] : 0.0f,
              .left = X(band.hz) > area.getCentreX(),
              .asleep = !band.on});
  }
  audio::look::Place(g, backdrop_.Glass(), getLocalBounds());
}

// The spectrum, and the red earth in front of it.
void Scene::DrawHills(juce::Graphics& g) const {
  const auto width = static_cast<float>(getWidth()), height = static_cast<float>(getHeight());
  const float ground = height - kGround;
  // Worn down, as the lowest notes come in steps.
  auto levels = spectrum_.db();
  for (int pass = 0; pass < 3; ++pass)
    for (size_t i = 1; i + 1 < levels.size(); ++i)
      levels[i] = 0.25f * (levels[i - 1] + levels[i + 1]) + 0.5f * levels[i];
  const auto top = [&](size_t i) {
    return juce::Point<float>(X(audio::Spectrum::Hz(i)), HillY(std::min(levels[i], 0.0f)));
  };
  juce::Path hills;
  hills.startNewSubPath(0.0f, height);
  hills.lineTo(0.0f, top(0).y);
  for (size_t i = 0; i + 1 < levels.size(); ++i)
    hills.quadraticTo(top(i), (top(i) + top(i + 1)) / 2.0f);
  hills.lineTo(width, top(levels.size() - 1).y);
  hills.lineTo(width, height);
  hills.closeSubPath();
  g.setGradientFill(juce::ColourGradient::vertical(kHills.withAlpha(0.5f), HillY(0.0f),
                                                   kHills.withAlpha(0.3f), ground));
  g.fillPath(hills);
  g.setColour(kHills.withAlpha(0.6f));
  g.strokePath(hills, juce::PathStrokeType(1.0f));
  g.setGradientFill(juce::ColourGradient::vertical(kEarth, ground, kEarth.darker(0.45f), height));
  g.fillRect(0.0f, ground, width, kGround);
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
    g.setColour(juce::Colour(0xfffff3e2));
    g.drawText(
        text,
        juce::Rectangle<float>(6.0f * kGrid, 2.0f * kGrid).withCentre({x, height - kGround / 2.0f}),
        juce::Justification::centred, false);
  }
}

// One at each end, marked with the levels, above their lines so that the wire is clear of them.
void Scene::DrawPoles(juce::Graphics& g) const {
  const auto width = static_cast<float>(getWidth()), height = static_cast<float>(getHeight());
  const juce::Colour wood(0xff5b3a31);
  for (float x : {0.5f * kGrid, width - 1.5f * kGrid}) {
    const juce::Rectangle<float> pole(x, 2.0f * kGrid, kGrid, height - 3.0f * kGrid);
    g.setGradientFill(juce::ColourGradient::horizontal(wood.brighter(0.35f), pole.getX(),
                                                       wood.darker(0.3f), pole.getRight()));
    g.fillRect(pole);
  }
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
  g.setColour(kBirds[band].face.withAlpha(0.45f));
  g.fillPath(reach);
}

}  // namespace galah
