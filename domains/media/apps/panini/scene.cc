#include "domains/media/apps/panini/scene.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "domains/media/apps/panini/colours.h"
#include "domains/media/libs/audio/ui/look.h"

namespace panini {
namespace {

using audio::StereoPart;
using audio::look::kGrid;

constexpr float kLowest = 20.0f, kHighest = 20000.0f;
constexpr float kFramesPerSecond = 30.0f;
constexpr float kSide = 5.0f * kGrid;  // Past each end of the curve, for the levels.
constexpr float kFoot = 4.0f * kGrid;  // Below the plot, for the frequencies.
constexpr float kReach = 24.0f;        // From the middle of one, for the mouse.

audio::EqualizerSettings AllOn(audio::EqualizerSettings settings) {
  for (auto& band : settings.bands) band.on = true;
  return settings;
}

float ValueOf(const juce::RangedAudioParameter& parameter) {
  return parameter.convertFrom0to1(parameter.getValue());
}
// The outline of a line, which is dashed for the side.
juce::Path Stroked(const juce::Path& line, StereoPart part) {
  constexpr float kDashes[] = {7.0f, 4.0f};
  const juce::PathStrokeType stroke(2.5f, juce::PathStrokeType::curved);
  juce::Path outline;
  part == StereoPart::kMid ? stroke.createStrokedPath(outline, line)
                           : stroke.createDashedStroke(outline, line, kDashes, 2);
  return outline;
}
float Within(const juce::RangedAudioParameter& parameter, float value) {
  const auto& range = parameter.getNormalisableRange();
  return std::clamp(value, range.start, range.end);
}

}  // namespace

Scene::Scene(juce::AudioProcessorValueTreeState& state, const audio::Recent& recent,
             const Moves& moves, audio::look::Backdrop& backdrop)
    : state_(state),
      reader_(state),
      recent_(recent),
      moves_(moves),
      backdrop_(backdrop),
      settings_(Heard()),
      sample_rate_(SampleRate()),
      count_(recent.count()),
      curve_(settings_, sample_rate_),
      rest_(curve_),
      all_on_(AllOn(settings_), sample_rate_) {
  setComponentID("scene");
  setTitle("Equalizer curve");
  const auto refresh = [this](float) { Refresh(); };
  for (const auto& ids : kBands) {
    auto &freq = *state.getParameter(ids.freq), &gain = *state.getParameter(ids.gain),
         &width = *state.getParameter(ids.width), &range = *state.getParameter(ids.range);
    bands_.push_back(std::unique_ptr<Band>(new Band{freq,
                                                    gain,
                                                    width,
                                                    range,
                                                    {freq, refresh},
                                                    {gain, refresh},
                                                    {width, refresh},
                                                    {range, refresh}}));
    for (const char* id : {ids.shape, ids.on, ids.channel})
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
  (audio::IsCut(drag_->shape) ? band.set_width : band.set_gain).endGesture();
  drag_.reset();
}

float Scene::SampleRate() const {
  const double rate = state_.processor.getSampleRate();
  return rate > 0.0 ? static_cast<float>(rate) : 48000.0f;
}

audio::EqualizerSettings Scene::Heard() const {
  auto settings = reader_.Read();
  if (state_.processor.getMainBusNumOutputChannels() != 1) return settings;
  for (auto& band : settings.bands) {
    band.on = band.on && band.on_mid;
    band.on_mid = band.on_side = true;
  }
  return settings;
}

bool Scene::split() const {
  return std::ranges::any_of(settings_.bands,
                             [](const auto& band) { return band.on_mid != band.on_side; });
}

StereoPart Scene::LineOf(size_t band) const {
  return settings_.bands[band].on_mid ? StereoPart::kMid : StereoPart::kSide;
}

void Scene::Refresh() {
  const bool mono = state_.processor.getMainBusNumOutputChannels() == 1;
  if (mono != mono_) on_mono(mono_ = mono);
  const auto settings = Heard();
  const float rate = SampleRate();
  if (settings == settings_ && rate == sample_rate_) return;
  settings_ = settings;
  sample_rate_ = rate;
  rest_ = {settings, rate};
  curve_ = {Now(), rate};
  all_on_ = {AllOn(Now()), rate};
  lines_ = {};
  repaint();
}

audio::EqualizerSettings Scene::Now() const {
  auto settings = settings_;
  for (size_t i = 0; i < moved_.size(); ++i) settings.bands[i].gain_db += moved_[i];
  return settings;
}

void Scene::Follow() {
  constexpr float kStep = 0.1f;  // dB, which is less than shows.
  const std::uint32_t count = recent_.count();
  since_ = count == count_ ? since_ + 1.0f / kFramesPerSecond : 0.0f;
  count_ = count;
  auto moved = moved_;
  for (size_t i = 0; i < moved.size(); ++i) {
    const float to = since_ < kGone ? moves_[i].load(std::memory_order_relaxed) : 0.8f * moved[i];
    moved[i] = kStep * std::trunc(to / kStep);
  }
  if (moved == moved_) return;
  moved_ = moved;
  curve_ = {Now(), sample_rate_};
  all_on_ = {AllOn(Now()), sample_rate_};
  lines_ = {};
  repaint();
}

void Scene::timerCallback() {
  Refresh();
  Follow();
  if (spectrum_.Update(recent_, sample_rate_, 1.0f / kFramesPerSecond, isVisible())) repaint();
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
  return juce::jmap(db, kMostDb, -kMostDb, 2.0f * kGrid,
                    static_cast<float>(getHeight()) - kFoot - kGrid);
}

float Scene::SpectrumY(float db) const {
  return juce::jmap(db, audio::Spectrum::kFloorDb, 0.0f,
                    static_cast<float>(getHeight()) - kFoot + 2.0f, 6.0f * kGrid);
}

juce::Point<float> Scene::At(size_t band) const {
  const float hz = settings_.bands[band].hz;
  const float own = settings_.bands[band].on ? 0.0f : all_on_.Db(band, hz);
  return {X(hz), Y(std::clamp(rest_.Db(LineOf(band), hz) + own, -kMostDb, kMostDb))};
}

std::optional<size_t> Scene::Under(juce::Point<float> at) const {
  std::optional<size_t> nearest;
  float least = kReach;
  // The last is drawn on top.
  for (size_t i = bands_.size(); i-- > 0;) {
    const float away = At(i).getDistanceFrom(at);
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
  juce::String text = kBands[*over_].name;
  const auto& settings = settings_.bands[*over_];
  // Of what is set, as in mono neither is shown.
  if (const auto set = reader_.Read().bands[*over_]; set.on_mid != set.on_side)
    text << (set.on_mid ? " (Mid)" : mono_ ? " (Side, silent in mono)" : " (Side)");
  text << " " << band.freq.getCurrentValueAsText();
  if (!audio::IsCut(settings.shape)) {
    text << dot << band.gain.getCurrentValueAsText();
    if (settings.range_db != 0.0f)
      text << ", " << band.range.getCurrentValueAsText() << " when loud";
  }
  on_hint(text + dot + band.width.getCurrentValueAsText() + dot + "scroll for width" + dot +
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
           .height_db = audio::IsCut(shape) ? juce::Decibels::gainToDecibels(static_cast<float>(
                                                  audio::SharpnessOf(ValueOf(band.width))))
                                            : ValueOf(band.gain),
           .shape = shape};
  band.set_freq.beginGesture();
  (audio::IsCut(shape) ? band.set_width : band.set_gain).beginGesture();
}

void Scene::mouseDrag(const juce::MouseEvent& event) {
  if (!drag_) return;
  Band& band = *bands_[*over_];
  const auto moved = event.position - event.mouseDownPosition;
  band.set_freq.setValueAsPartOfGesture(
      Within(band.freq, drag_->hz * Hz(kSide + moved.x) / kLowest));
  // So that one by itself stays under the mouse.
  const float up = moved.y / (Y(1.0f) - Y(0.0f));
  if (audio::IsCut(drag_->shape)) {
    band.set_width.setValueAsPartOfGesture(
        Within(band.width, static_cast<float>(audio::OctavesOf(
                               juce::Decibels::decibelsToGain(drag_->height_db + up, -200.0f)))));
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
  reset(bands_[*band]->range, bands_[*band]->set_range);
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

const juce::Path& Scene::Line(StereoPart part) {
  juce::Path& outline = lines_[static_cast<size_t>(part)];
  if (!outline.isEmpty()) return outline;
  const float right = static_cast<float>(getWidth()) - kSide;
  juce::Path line;
  for (float x = kSide; x <= right; ++x) {
    const juce::Point<float> at(
        x, Y(std::clamp(CurveDb(part, Hz(x)), -2.0f * kMostDb, 2.0f * kMostDb)));
    x == kSide ? line.startNewSubPath(at) : line.lineTo(at);
  }
  outline = Stroked(line, part);
  return outline;
}

void Scene::paint(juce::Graphics& g) {
  g.fillAll(kPaper.withAlpha(0.6f));
  DrawSpectrum(g);
  DrawScale(g);
  {
    const juce::Graphics::ScopedSaveState saved(g);
    g.reduceClipRegion(getLocalBounds()
                           .withTrimmedBottom(juce::roundToInt(kFoot))
                           .reduced(juce::roundToInt(kSide), 0));
    if (over_) DrawReach(g, *over_);
    DrawLines(g);
    for (size_t i = 0; i < bands_.size(); ++i) DrawRange(g, i);
    if (over_ && settings_.bands[*over_].shape == audio::BandShape::kBell) DrawWidth(g, *over_);
  }
  if (split()) DrawNames(g);
  for (size_t i = 0; i < bands_.size(); ++i)
    if (over_ != i) DrawPoint(g, i);
  if (over_) DrawPoint(g, *over_);
  audio::look::Place(g, backdrop_.Glass(), getLocalBounds());
}

void Scene::DrawSpectrum(juce::Graphics& g) const {
  const auto width = static_cast<float>(getWidth()), height = static_cast<float>(getHeight());
  // Worn down, as the lowest notes come in steps.
  auto levels = spectrum_.db();
  for (int pass = 0; pass < 3; ++pass)
    for (size_t i = 1; i + 1 < levels.size(); ++i)
      levels[i] = 0.25f * (levels[i - 1] + levels[i + 1]) + 0.5f * levels[i];
  const auto top = [&](size_t i) {
    return juce::Point<float>(std::min(X(audio::Spectrum::Hz(i)), width - kSide),
                              SpectrumY(std::min(levels[i], 0.0f)));
  };
  juce::Path area;
  area.startNewSubPath(kSide, height);
  area.lineTo(top(0));
  for (size_t i = 0; i + 1 < levels.size(); ++i)
    area.quadraticTo(top(i), (top(i) + top(i + 1)) / 2.0f);
  area.lineTo(top(levels.size() - 1));
  area.lineTo(width - kSide, height);
  area.closeSubPath();
  const juce::Graphics::ScopedSaveState saved(g);
  g.reduceClipRegion(getLocalBounds().withTrimmedBottom(juce::roundToInt(kFoot)));
  g.setGradientFill(juce::ColourGradient::vertical(juce::Colour(0x48a08f78), SpectrumY(0.0f),
                                                   juce::Colour(0x20a08f78), height - kFoot));
  g.fillPath(area);
}

void Scene::DrawScale(juce::Graphics& g) const {
  const auto width = static_cast<float>(getWidth()), height = static_cast<float>(getHeight());
  g.setFont(audio::look::Type());
  for (int db = -18; db <= 18; db += 6) {
    const float y = Y(static_cast<float>(db));
    g.setColour(kInk.withAlpha(db == 0 ? 0.25f : 0.08f));
    g.fillRect(kSide, y - 0.5f, width - 2.0f * kSide, 1.0f);
    g.setColour(kInk.withAlpha(0.75f));
    g.drawText((db > 0 ? "+" : "") + juce::String(db),
               juce::Rectangle<float>(0.0f, y - kGrid, kSide - kGrid, 2.0f * kGrid),
               juce::Justification::centredRight, false);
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
    g.setColour(kInk.withAlpha(0.08f));
    g.fillRect(x - 0.5f, Y(kMostDb), 1.0f, height - kFoot - Y(kMostDb));
    g.setColour(kInk.withAlpha(0.75f));
    g.drawText(
        text,
        juce::Rectangle<float>(6.0f * kGrid, 2.0f * kGrid).withCentre({x, height - kFoot / 2.0f}),
        juce::Justification::centred, false);
  }
}

// The mid's is on top where they meet.
void Scene::DrawLines(juce::Graphics& g) {
  g.setColour(kInk);
  if (split()) g.fillPath(Line(StereoPart::kSide));
  g.fillPath(Line(StereoPart::kMid));
}

// Beside where each line ends at rest, over a piece of it.
void Scene::DrawNames(juce::Graphics& g) const {
  constexpr float kTall = 2.5f * kGrid;
  const float right = static_cast<float>(getWidth()) - kSide;
  const float top = Y(kMostDb), bottom = Y(-kMostDb) - kTall;
  const float mid = Y(rest_.Db(StereoPart::kMid, Hz(right)));
  const float side = Y(rest_.Db(StereoPart::kSide, Hz(right)));
  const auto place = [&](float y) { return std::clamp(y - 0.5f * kTall, top, bottom); };
  // Apart enough to read, and still in the picture.
  float upper = place(std::min(mid, side)), lower = place(std::max(mid, side));
  if (lower - upper < kTall) {
    upper = std::clamp(0.5f * (upper + lower - kTall), top, bottom - kTall);
    lower = upper + kTall;
  }
  g.setFont(audio::look::Type());
  g.setColour(kInk);
  for (StereoPart part : {StereoPart::kMid, StereoPart::kSide}) {
    const bool is_mid = part == StereoPart::kMid;
    const juce::Rectangle<float> area(right + 0.5f * kGrid,
                                      std::round(is_mid == (mid <= side) ? upper : lower),
                                      kSide - 1.5f * kGrid, kTall);
    g.drawText(is_mid ? "Mid" : "Side", area.withHeight(2.0f * kGrid).withRight(right + kSide),
               juce::Justification::centredLeft, false);
    juce::Path piece;
    piece.startNewSubPath(area.getX(), area.getY() + 2.0f * kGrid);
    piece.lineTo(area.getRight(), area.getY() + 2.0f * kGrid);
    g.fillPath(Stroked(piece, part));
  }
}

// What this band does by itself.
void Scene::DrawReach(juce::Graphics& g, size_t band) const {
  const float right = static_cast<float>(getWidth()) - kSide;
  juce::Path reach;
  reach.startNewSubPath(kSide, Y(0.0f));
  for (float x = kSide; x <= right; x += 2.0f)
    reach.lineTo(x, Y(std::clamp(all_on_.Db(band, Hz(x)), -1.5f * kMostDb, 1.5f * kMostDb)));
  reach.lineTo(right, Y(0.0f));
  reach.closeSubPath();
  g.setColour(kBandColours[band].withAlpha(0.25f));
  g.fillPath(reach);
}

void Scene::DrawPoint(juce::Graphics& g, size_t band) const {
  const auto circle = [&](float size) {
    return juce::Rectangle<float>(size, size).withCentre(At(band));
  };
  const float size = over_ == band ? 1.25f * kPoint : kPoint;
  // Paper around it lifts it off the curve.
  g.setColour(kPaper);
  g.fillEllipse(circle(size + 4.0f));
  g.setColour(kBandColours[band]);
  settings_.bands[band].on ? g.fillEllipse(circle(size)) : g.drawEllipse(circle(size - 2.0f), 2.0f);
}

void Scene::DrawRange(juce::Graphics& g, size_t band) const {
  const auto& settings = settings_.bands[band];
  if (!settings.on || audio::IsCut(settings.shape) || settings.range_db == 0.0f) return;
  // A shelf is half way up at its frequency.
  const float far = settings.shape == audio::BandShape::kBell ? 1.0f : 0.5f;
  const float rest = rest_.Db(LineOf(band), settings.hz), end = rest + far * settings.range_db;
  const auto within = [this](float db) { return Y(std::clamp(db, -kMostDb, kMostDb)); };
  const float x = X(settings.hz);
  g.setColour(kBandColours[band]);
  g.fillRect(juce::Rectangle<float>({x - 1.0f, within(rest)}, {x + 1.0f, within(end)}));
  // One that goes on past the picture has no end in it.
  if (std::abs(end) <= kMostDb)
    g.fillRect(juce::Rectangle<float>(10.0f, 2.0f).withCentre({x, Y(end)}));
}

// Between where a bell has half its gain.
void Scene::DrawWidth(juce::Graphics& g, size_t band) const {
  const auto at = At(band);
  const float half = 0.5f * (X(2.0f * kLowest) - X(kLowest)) * settings_.bands[band].octaves;
  g.setColour(kBandColours[band]);
  g.fillRect(juce::Rectangle<float>(2.0f * half, 1.5f).withCentre(at));
  for (float side : {-half, half})
    g.fillRect(juce::Rectangle<float>(1.5f, 9.0f).withCentre(at.translated(side, 0.0f)));
}

}  // namespace panini
