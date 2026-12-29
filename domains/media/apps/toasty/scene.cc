#include "domains/media/apps/toasty/scene.h"

#include <algorithm>
#include <cmath>

#include "domains/media/libs/audio/ui/look.h"

namespace toasty {
namespace {

using audio::look::kGrid;

constexpr float kFloorDb = -60.0f;
constexpr float kFramesPerSecond = 30.0f;
constexpr float kFallDb = 24.0f / kFramesPerSecond;  // A frame.
constexpr int kLongestBlock = 8;                     // Frames. 8192 samples take 6.
constexpr float kUsual = 0.25f;                      // The tone it shows when there is no sound.
constexpr float kBreadDb = -20.0f, kCharcoalDb = 30.0f;  // What toasts nothing, and everything.
constexpr float kTallest = 1.35f;                        // Room on the slice, for a leaning tube.
constexpr float kCycles = 2.0f;

const juce::Rectangle<float> kBody(3.0f * kGrid, 2.5f * kGrid, 40.0f * kGrid, 28.0f * kGrid);
const juce::Rectangle<float> kFront =
    kBody.withWidth(28.0f * kGrid).withHeight(24.0f * kGrid).translated(2.0f * kGrid, 2.0f * kGrid);
const juce::Colour kGoesIn{0xff64493a};

juce::Colour Toast(float burnt, bool crust) {
  juce::ColourGradient tint;
  tint.addColour(0.0, juce::Colour(crust ? 0xffd9a45f : 0xfff8e8c6));
  tint.addColour(0.35, juce::Colour(crust ? 0xffa8672b : 0xffe6b468));
  tint.addColour(0.7, juce::Colour(crust ? 0xff5e3216 : 0xff9c5d28));
  tint.addColour(1.0, juce::Colour(crust ? 0xff1c100a : 0xff3b2417));
  return tint.getColourAtPosition(static_cast<double>(std::clamp(burnt, 0.0f, 1.0f)));
}

}  // namespace

juce::Path SlicePath(juce::Rectangle<float> area) {
  const auto at = [&](float x, float y) { return area.getRelativePoint(x, y); };
  juce::Path slice;
  slice.startNewSubPath(at(0.13f, 1.0f));
  slice.quadraticTo(at(0.06f, 1.0f), at(0.06f, 0.93f));
  slice.lineTo(at(0.06f, 0.42f));
  slice.cubicTo(at(-0.03f, 0.34f), at(-0.04f, 0.0f), at(0.24f, 0.0f));
  slice.lineTo(at(0.76f, 0.0f));
  slice.cubicTo(at(1.04f, 0.0f), at(1.03f, 0.34f), at(0.94f, 0.42f));
  slice.lineTo(at(0.94f, 0.93f));
  slice.quadraticTo(at(0.94f, 1.0f), at(0.87f, 1.0f));
  slice.closeSubPath();
  return slice;
}

void DrawSlice(juce::Graphics& g, juce::Rectangle<float> area, float burnt) {
  const float crust = 0.035f * area.getWidth();
  g.setColour(Toast(burnt, true));
  g.fillPath(SlicePath(area));
  const auto crumb = area.reduced(crust);
  // Paler in the middle, where it is thickest.
  g.setGradientFill(juce::ColourGradient(
      Toast(burnt - 0.08f, false), crumb.getCentre(), Toast(burnt + 0.05f, false),
      crumb.getCentre().translated(0.6f * crumb.getWidth(), 0.0f), true));
  g.fillPath(SlicePath(crumb));
  juce::Random random(5);  // The same holes every time.
  g.setColour(Toast(burnt, true).withAlpha(0.22f));
  for (int i = 0; i < 60; ++i) {
    const auto at = crumb.reduced(0.1f * crumb.getWidth())
                        .getRelativePoint(random.nextFloat(), random.nextFloat());
    const float size = area.getWidth() * (0.006f + 0.014f * random.nextFloat());
    g.fillEllipse(juce::Rectangle(1.4f * size, size).withCentre(at));
  }
}

void DrawBody(juce::Graphics& g, juce::Rectangle<float> area, float corner) {
  g.setColour(juce::Colour(0xff3a221a));
  for (float x : {0.12f, 0.88f})
    g.fillRoundedRectangle(juce::Rectangle(0.12f * area.getWidth(), 0.09f * area.getHeight())
                               .withCentre(area.getRelativePoint(x, 1.01f)),
                           0.03f * area.getHeight());
  g.setGradientFill(juce::ColourGradient(kEnamel.brighter(0.35f), 0.0f, area.getY(),
                                         kEnamel.darker(0.35f), 0.0f, area.getBottom(), false));
  g.fillRoundedRectangle(area, corner);
  g.setColour(juce::Colours::white.withAlpha(0.4f));
  g.fillRoundedRectangle(area.reduced(corner, 0.0f)
                             .withHeight(0.022f * area.getHeight())
                             .translated(0.0f, 0.025f * area.getHeight()),
                         0.011f * area.getHeight());
}

void DrawLever(juce::Graphics& g, juce::Rectangle<float> area, juce::Colour face) {
  const float corner = 0.35f * area.getHeight();
  g.setColour(juce::Colour(0x66200c06));
  g.fillRoundedRectangle(area.translated(0.0f, 0.15f * area.getHeight()), corner);
  g.setColour(face);
  g.fillRoundedRectangle(area, corner);
  g.setColour(juce::Colour(0xff64493a));
  for (float y : {0.38f, 0.62f})
    g.fillRect(juce::Rectangle(0.4f * area.getWidth(), 0.07f * area.getHeight())
                   .withCentre(area.getRelativePoint(0.5f, y)));
}

float Scene::Tone::In(float along) const {
  return peak * std::sin(juce::MathConstants<float>::twoPi * kCycles * along);
}

float Scene::Tone::Out(float along) const {
  const float in = In(along);
  return in + mix * (curve.Played(in) - in);
}

Scene::Scene(juce::AudioProcessorValueTreeState& state, Meter& meter,
             audio::look::Backdrop& backdrop)
    : reader_(state),
      meter_(meter),
      backdrop_(backdrop),
      drive_(AddHandle(*state.getParameter(id::kDrive),
                       [this](float start, float up) {
                         return start - audio::kMostDriveDb * up / Slot().getHeight();
                       })),
      shape_(*state.getParameter(id::kShape), [this](float) { repaint(); }),
      mix_(*state.getParameter(id::kMix), [this](float) { repaint(); }),
      level_db_(kFloorDb) {
  setComponentID("scene");
  setTitle("A slice that toasts as the sound is driven, and a wave before and after");
  meter_.Take();  // From before anyone looked.
  startTimerHz(static_cast<int>(kFramesPerSecond));
}

void Scene::timerCallback() {
  if (const auto peak = meter_.Take()) {
    last_ = *peak;
    waited_ = 0;
  } else if (++waited_ > kLongestBlock) {
    last_ = 0.0f;
  }
  const float level_db =
      std::max(juce::Decibels::gainToDecibels(last_, kFloorDb), level_db_ - kFallDb);
  const bool bypassed = meter_.bypassed();
  if (level_db == level_db_ && bypassed == bypassed_) return;
  level_db_ = level_db;
  bypassed_ = bypassed;
  repaint();
}

float Scene::Reach() const { return juce::Decibels::decibelsToGain(level_db_, kFloorDb); }

float Scene::Burnt() const {
  if (bypassed_ || level_db_ <= kFloorDb) return 0.0f;
  return std::clamp((level_db_ + drive_.Value() - kBreadDb) / (kCharcoalDb - kBreadDb), 0.0f, 1.0f);
}

Scene::Tone Scene::Now() const {
  const auto settings = reader_.Read();
  const float peak = level_db_ > kFloorDb ? Reach() : kUsual;
  Tone tone{{settings.shape, settings.drive_db, peak}, peak, bypassed_ ? 0.0f : settings.mix};
  float tallest = peak;
  constexpr int kPlaces = 200;
  for (int i = 0; i < kPlaces; ++i)
    tallest = std::max(tallest, std::abs(tone.Out(static_cast<float>(i) / kPlaces / kCycles)));
  tone.scale = 0.42f * Waves().getHeight() / tallest;
  return tone;
}

juce::Rectangle<float> Scene::Slice() const { return kFront.reduced(2.5f * kGrid, 1.0f * kGrid); }

juce::Rectangle<float> Scene::Slot() const {
  return kBody.withTrimmedTop(4.0f * kGrid)
      .withTrimmedBottom(4.0f * kGrid)
      .withTrimmedLeft(kFront.getRight() - kBody.getX())
      .withSizeKeepingCentre(0.75f * kGrid, kBody.getHeight() - 8.0f * kGrid);
}

juce::Rectangle<float> Scene::Lever() const {
  const float down = drive_.Value() / audio::kMostDriveDb;
  return juce::Rectangle<float>(6.0f * kGrid, 2.75f * kGrid)
      .withCentre(Slot().getRelativePoint(0.5f, down));
}

juce::Rectangle<float> Scene::Waves() const {
  return {kBody.getRight() + 3.0f * kGrid, kBody.getY(),
          static_cast<float>(getWidth()) - kBody.getRight() - 6.0f * kGrid,
          kBody.getHeight() - 3.0f * kGrid};
}

std::array<Scene::Key, 2> Scene::Keys() const {
  const auto row = Waves().withHeight(3.0f * kGrid).withY(Waves().getBottom());
  const auto words = [&](float x) {
    return row.withX(row.getX() + x * kGrid).withWidth(8.5f * kGrid);
  };
  return {Key{"Goes in", kGoesIn, 1.5f, words(3.25f)},
          Key{"Comes out", kEnamel, audio::look::kStroke, words(14.75f)}};
}

juce::Point<float> Scene::On(const audio::OverdriveCurve& curve, float in) const {
  const auto area = Slice().reduced(0.13f * Slice().getWidth(), 0.09f * Slice().getHeight());
  return area.getRelativePoint((in + 1.0f) / 2.0f, 0.5f - curve.At(in) / kTallest / 2.0f);
}

juce::Point<float> Scene::OnCurve(float in) const { return On(Now().curve, in); }

juce::Point<float> Scene::OnWaves(float along, float height) const {
  const auto area = Waves();
  return {area.getX() + along * area.getWidth(), area.getCentreY() - height};
}

juce::Point<float> Scene::GoesIn(float along) const {
  const auto tone = Now();
  return OnWaves(along, tone.scale * tone.In(along));
}

juce::Point<float> Scene::ComesOut(float along) const {
  const auto tone = Now();
  return OnWaves(along, tone.scale * tone.Out(along));
}

audio::Draggable::Handle* Scene::Under(juce::Point<float> at) {
  return Lever().expanded(0.75f * kGrid).contains(at) ? &drive_ : nullptr;
}

void Scene::paint(juce::Graphics& g) {
  const auto tone = Now();
  DrawToaster(g);
  DrawCurve(g, tone);
  DrawSlot(g);
  DrawWaves(g, tone);
  audio::look::Place(g, backdrop_.Glass(), getLocalBounds());
}

void Scene::DrawToaster(juce::Graphics& g) const {
  g.setColour(backdrop_.theme().ink.withAlpha(0.16f));
  g.fillEllipse(kBody.withTop(kBody.getBottom() - kGrid).expanded(kGrid, 0.0f).translated(0, 8.0f));
  DrawBody(g, kBody, 4.0f * kGrid);
  g.setColour(juce::Colour(0xfff3dcc0));
  g.fillRoundedRectangle(kFront.expanded(3.0f), 2.0f * kGrid + 3.0f);
  g.setColour(juce::Colour(0xff2a1610));
  g.fillRoundedRectangle(kFront, 2.0f * kGrid);
  // The elements, as hot as they are set.
  const float hot = drive_.Value() / audio::kMostDriveDb;
  for (int i = 0; i < 7; ++i) {
    const auto wire = kFront.reduced(kGrid, 0.0f)
                          .withHeight(3.0f)
                          .withY(kFront.getY() + (2.0f + 3.25f * static_cast<float>(i)) * kGrid);
    g.setColour(juce::Colour(0xffff7a1f).withAlpha(0.45f * hot));
    g.fillRoundedRectangle(wire.expanded(3.0f), 4.5f);
    g.setColour(juce::Colour(0xff6b3a26).interpolatedWith(juce::Colour(0xffffc26b), hot));
    g.fillRoundedRectangle(wire, 1.5f);
  }
  DrawSlice(g, Slice(), Burnt());
}

void Scene::DrawCurve(juce::Graphics& g, const Tone& tone) const {
  const auto line = [&](float from, float to) {
    constexpr int kSteps = 400;
    juce::Path path;
    for (int i = 0; i <= kSteps; ++i) {
      const auto at = On(tone.curve, std::lerp(from, to, static_cast<float>(i) / kSteps));
      i == 0 ? path.startNewSubPath(at) : path.lineTo(at);
    }
    return path;
  };
  const auto stroke = [&](const juce::Path& path, float width, juce::Colour colour) {
    g.setColour(colour);
    g.strokePath(path, juce::PathStrokeType(width, juce::PathStrokeType::curved,
                                            juce::PathStrokeType::rounded));
  };
  const auto all = line(-1.0f, 1.0f);
  const float reach = std::min(Reach(), 1.0f);
  const auto used = line(-reach, reach);
  stroke(all, 5.0f, juce::Colours::white);
  stroke(used, 8.0f, juce::Colours::white);
  stroke(all, 2.0f, kEnamel);
  stroke(used, 4.5f, kEnamel);
}

void Scene::DrawSlot(juce::Graphics& g) const {
  const auto slot = Slot();
  g.setColour(juce::Colour(0xfff3dcc0).withAlpha(0.75f));
  for (int db = 0; db <= static_cast<int>(audio::kMostDriveDb); db += 6)
    for (float side : {-1.0f, 1.0f})
      g.fillRect(
          juce::Rectangle<float>(db % 12 == 0 ? 10.0f : 6.0f, 1.5f)
              .withCentre(slot.getRelativePoint(0.5f, static_cast<float>(db) / audio::kMostDriveDb)
                              .translated(side * 1.75f * kGrid, 0.0f)));
  g.setColour(juce::Colour(0xff2a1610));
  g.fillRoundedRectangle(slot.expanded(0.0f, 0.5f * kGrid), slot.getWidth() / 2.0f);
  DrawLever(g, Lever(), juce::Colour(0xfffff6e6).darker(over() == &drive_ ? 0.0f : 0.06f));
}

void Scene::DrawWaves(juce::Graphics& g, const Tone& tone) const {
  const auto& theme = backdrop_.theme();
  const auto area = Waves();
  const auto pane = area.withBottom(kBody.getBottom());
  g.setColour(juce::Colour(0xfffffaf0).withAlpha(0.86f));
  g.fillRoundedRectangle(pane, 1.5f * kGrid);
  g.setColour(theme.ink.withAlpha(0.15f));
  g.fillRect(area.withHeight(1.0f).withY(area.getCentreY() - 0.5f));
  const auto wave = [&](float (Tone::*height)(float) const) {
    juce::Path path;
    const int steps = 2 * juce::roundToInt(area.getWidth());
    for (int i = 0; i <= steps; ++i) {
      const float along = static_cast<float>(i) / static_cast<float>(steps);
      const auto at = OnWaves(along, tone.scale * (tone.*height)(along));
      i == 0 ? path.startNewSubPath(at) : path.lineTo(at);
    }
    return path;
  };
  const auto out = wave(&Tone::Out);
  auto under = out;
  under.lineTo(area.getRight(), area.getCentreY());
  under.lineTo(area.getX(), area.getCentreY());
  under.closeSubPath();
  g.setColour(kEnamel.withAlpha(0.12f));
  g.fillPath(under);
  g.setColour(kGoesIn);
  g.strokePath(wave(&Tone::In), juce::PathStrokeType(1.5f, juce::PathStrokeType::curved));
  g.setColour(kEnamel);
  g.strokePath(out, juce::PathStrokeType(audio::look::kStroke, juce::PathStrokeType::curved));

  g.setFont(audio::look::Type());
  for (const auto& key : Keys()) {
    g.setColour(key.colour);
    g.fillRect(juce::Rectangle<float>(2.0f * kGrid, key.thick)
                   .withCentre({key.area.getX() - 1.5f * kGrid, key.area.getCentreY()}));
    g.setColour(theme.ink);
    g.drawText(key.words, key.area, juce::Justification::centredLeft, false);
  }
}

}  // namespace toasty
