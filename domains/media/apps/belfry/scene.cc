#include "domains/media/apps/belfry/scene.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <utility>

#include "domains/media/apps/belfry/night.h"
#include "domains/media/libs/audio/ui/look.h"
#include "domains/media/libs/audio/ui/poster.h"

namespace belfry {
namespace {

using audio::Reverb;
using audio::look::kGrid;

constexpr int kLongestBlock = 8;  // Frames. 8192 samples take 6.
constexpr int kBats = 110;
constexpr float kFurthest = Reverb::kLongest + Reverb::kLongestPreDelay;
constexpr float kStart = 21.0f * kGrid, kEnd = 5.0f * kGrid;  // Room at either side.
constexpr float kBeam = 2.0f * kGrid;                         // Where the bell hangs.
constexpr float kBellAt = 10.0f * kGrid;
constexpr float kSmallBell = 6.0f * kGrid, kLargeBell = 19.0f * kGrid;
constexpr float kMoon = 6.0f * kGrid;
constexpr float kLargest = 38.0f, kSmallest = 9.0f;  // Bats.
constexpr float kFloorDb = -72.0f;
constexpr float kTwoPi = juce::MathConstants<float>::twoPi;

// Where a size is between the smallest and the largest, by ratio, and the other way.
float ShareOf(float metres) {
  return std::log(metres / Reverb::kSmallest) / std::log(Reverb::kLargest / Reverb::kSmallest);
}
float MetresAt(float share) {
  return Reverb::kSmallest * std::pow(Reverb::kLargest / Reverb::kSmallest, share);
}

}  // namespace

Scene::Scene(juce::AudioProcessorValueTreeState& state, Meter& meter,
             audio::look::Backdrop& backdrop, const juce::Image& moon)
    : reader_(state),
      meter_(meter),
      backdrop_(backdrop),
      moon_(moon),
      // By its rim, which goes down as it grows.
      size_(AddHandle(*state.getParameter(id::kSize),
                      [](float start, float up) {
                        return MetresAt(std::clamp(ShareOf(start) - up / (kLargeBell - kSmallBell),
                                                   0.0f, 1.0f));
                      })),
      decay_(AddHandle(
          *state.getParameter(id::kDecay),
          [this](float start, float right) {
            const float wait = reader_.Read().pre_delay_s;
            return SecondsAt(Across(wait + start) + right) - wait;
          },
          Way::kAcross)),
      pre_delay_(*state.getParameter(id::kPreDelay), [this](float) { repaint(); }),
      damping_(*state.getParameter(id::kDamping), [this](float) { repaint(); }),
      flutter_(*state.getParameter(id::kFlutter), [this](float) { repaint(); }),
      bats_(*state.getParameter(id::kBats), [this](float) { repaint(); }),
      width_(*state.getParameter(id::kWidth), [this](float) { repaint(); }) {
  setComponentID("scene");
  setTitle("A bell, and the bats that leave it for the moon as the sound fades");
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
  std::shift_right(past_.begin(), past_.end(), 1);
  past_.front() = last_;
  // Not at once, or it would jump.
  const float pull = meter_.bypassed() ? 0.0f : std::min(last_, 1.0f);
  ringing_ = std::max(0.95f * ringing_, std::min(pull, ringing_ + 0.12f));
  if (ringing_ < 0.01f) ringing_ = 0.0f;
  const bool moved = std::exchange(moving_, ringing_ > 0.0f || AnyAwake());
  if (moving_) ++frame_;
  if (moving_ || moved) repaint();
}

// The cube root, so that a closet has room and half a minute fits.
float Scene::Across(float seconds) const {
  const float length = static_cast<float>(getWidth()) - kStart - kEnd;
  return kStart + length * std::cbrt(seconds / kFurthest);
}

float Scene::SecondsAt(float x) const {
  const float length = static_cast<float>(getWidth()) - kStart - kEnd;
  const float along = std::clamp((x - kStart) / length, 0.0f, 1.0f);
  return kFurthest * along * along * along;
}

float Scene::Horizon() const { return static_cast<float>(getHeight()) - 7.5f * kGrid; }

juce::Rectangle<float> Scene::Bell() const {
  const float share = ShareOf(reader_.Read().size_m);
  return BellArea({kBellAt, kBeam}, kSmallBell + (kLargeBell - kSmallBell) * share);
}

juce::Rectangle<float> Scene::Moon() const {
  const auto settings = reader_.Read();
  return juce::Rectangle<float>(kMoon, kMoon)
      .withCentre({Across(settings.pre_delay_s + settings.decay_s), 5.5f * kGrid});
}

std::vector<Scene::Bat> Scene::Flock() const {
  const auto settings = reader_.Read();
  const float left = Across(settings.pre_delay_s);
  const float right = Across(settings.pre_delay_s + settings.decay_s);
  const float top = 2.5f * kGrid, bottom = Horizon() - 1.5f * kGrid;
  const float middle = (top + bottom) / 2.0f + kGrid;
  // How much sooner than the rest the highs are gone.
  const float highs = Reverb::HighsLast(settings);
  std::vector<Bat> flock;
  flock.reserve(kBats);
  juce::Random random(3);  // The same flock every time.
  for (int i = 0; i < kBats; ++i) {
    // Spread out evenly, and then a little less so.
    const float along = (static_cast<float>(i) + random.nextFloat()) / kBats;
    const float off = 2.0f * random.nextFloat() - 1.0f;
    const float phase = random.nextFloat(), pace = 1.6f + 1.4f * random.nextFloat();
    const bool high = i % 2 == 1, flies = random.nextFloat() < settings.flight;
    const float x = left + (right - left) * along;
    const float seconds = std::max(0.0f, SecondsAt(x) - settings.pre_delay_s);
    const float decay = settings.decay_s * (high ? highs : 1.0f);
    if (seconds > decay) continue;
    const float level = std::pow(10.0f, -3.0f * seconds / decay);
    const float left_of_it = 1.0f - seconds / decay;
    const float size = (kSmallest + (kLargest - kSmallest) * left_of_it) * (high ? 0.55f : 1.0f);
    const float now = static_cast<float>(frame_) / kFramesPerSecond;
    const float sway = settings.flutter * 2.2f * kGrid * std::sin(kTwoPi * (0.5f * now + phase));
    float y = middle + off * (0.25f + 0.75f * settings.width) * 0.5f * (bottom - top) *
                           (0.55f + 0.45f * left_of_it);
    if (flies) y += (top - y) * std::min(1.0f, 1.4f * along);
    flock.push_back({.at = {x, std::clamp(y + sway, top, bottom)},
                     .size = flies ? 0.8f * size : size,
                     .seconds = settings.pre_delay_s + seconds,
                     .level = level,
                     .beat = std::sin(kTwoPi * (pace * now + 3.0f * phase)),
                     .high = high,
                     .flies = flies});
  }
  return flock;
}

float Scene::Awake(const Bat& bat) const {
  if (meter_.bypassed()) return 0.0f;
  const auto frame = static_cast<size_t>(std::lround(bat.seconds * kFramesPerSecond));
  const float db = juce::Decibels::gainToDecibels(
      past_[std::min(frame, past_.size() - 1)] * bat.level, kFloorDb);
  return std::clamp(1.0f - db / kFloorDb, 0.0f, 1.0f);
}

bool Scene::AnyAwake() const {
  if (meter_.bypassed()) return false;
  const auto settings = reader_.Read();
  const auto last =
      static_cast<std::ptrdiff_t>((settings.pre_delay_s + settings.decay_s) * kFramesPerSecond) + 2;
  return std::ranges::any_of(
      past_.begin(), past_.begin() + std::min(last, std::ssize(past_)),
      [](float level) { return level > juce::Decibels::decibelsToGain(kFloorDb, 2 * kFloorDb); });
}

// Less for a larger one, which has less room.
float Scene::Swing() const {
  const float most = 0.25f * kSmallBell / Bell().getHeight();
  return most * ringing_ * std::sin(kTwoPi * 0.8f * static_cast<float>(frame_) / kFramesPerSecond);
}

audio::Draggable::Handle* Scene::Under(juce::Point<float> at) {
  if (Moon().expanded(0.5f * kGrid).contains(at)) return &decay_;
  return Bell().contains(at) ? &size_ : nullptr;
}

juce::String Scene::Tower() const {
  return "A tower " + size_.parameter.getCurrentValueAsText() + " across";
}

juce::String Scene::Fades() const {
  return decay_.parameter.getCurrentValueAsText() + " to the moon";
}

void Scene::paint(juce::Graphics& g) {
  DrawSky(g, getLocalBounds().toFloat().withBottom(Horizon() + 3.0f * kGrid));
  const auto moon = Moon();
  moonlight_.Draw(g, moon.getCentre(), (over() == &decay_ ? 1.9f : 1.5f) * kMoon,
                  kParchment.withAlpha(0.5f));
  g.setOpacity(1.0f);
  g.drawImage(moon_, moon);
  DrawTown(g);
  DrawFlock(g);
  DrawTower(g);
  DrawWords(g);
  audio::look::Place(g, backdrop_.Glass(), getLocalBounds());
}

// Roofs along the horizon, with the time in their walls.
void Scene::DrawTown(juce::Graphics& g) const {
  juce::Path town;
  const float width = static_cast<float>(getWidth()), ground = Horizon();
  town.startNewSubPath(0.0f, static_cast<float>(getHeight()));
  juce::Random random(11);
  for (float x = 0.0f; x < width;) {
    const float house = 18.0f + 30.0f * random.nextFloat();
    const float wall = ground + 6.0f - 10.0f * random.nextFloat();
    town.lineTo(x, wall);
    if (random.nextFloat() < 0.6f) town.lineTo(x + house / 2.0f, wall - 0.4f * house);
    town.lineTo(x + house, wall);
    x += house;
  }
  town.lineTo(width, static_cast<float>(getHeight()));
  town.closeSubPath();
  g.setColour(kInk);
  g.fillPath(town);
  g.setFont(audio::look::Type());
  for (float seconds : {0.0f, 0.1f, 0.5f, 1.0f, 2.0f, 5.0f, 10.0f, 20.0f, 30.0f}) {
    const float x = Across(seconds), y = ground + 1.6f * kGrid;
    g.setColour(kParchment.withAlpha(0.7f));
    g.fillRect(juce::Rectangle<float>(1.5f, 6.0f).withCentre({x, y}));
    g.setColour(backdrop_.theme().muted);
    g.drawText(seconds == 0.0f ? juce::String("0") : juce::String(seconds) + " s",
               juce::Rectangle<float>(6.0f * kGrid, 2.0f * kGrid).withCentre({x, y + 1.3f * kGrid}),
               juce::Justification::centred, false);
  }
}

// The opening that the bell hangs in, from inside.
void Scene::DrawTower(juce::Graphics& g) {
  const float high = static_cast<float>(getHeight()), side = kStart - 1.5f * kGrid;
  g.setColour(kInk);
  g.fillRect(juce::Rectangle<float>(0.0f, 0.0f, 1.5f * kGrid, high));
  g.fillRect(juce::Rectangle<float>(side - kGrid, 0.0f, kGrid, high));
  g.fillRect(juce::Rectangle<float>(0.0f, 0.0f, side, 1.25f * kGrid));
  juce::Path corners;
  for (const auto& [wall, way] : {std::pair(1.5f * kGrid, 1.0f), {side - kGrid, -1.0f}}) {
    corners.startNewSubPath(wall, kGrid);
    corners.lineTo(wall + way * 4.0f * kGrid, kGrid);
    corners.quadraticTo(wall, 1.5f * kGrid, wall, 7.0f * kGrid);
    corners.closeSubPath();
  }
  g.fillPath(corners);
  g.fillRect(juce::Rectangle<float>(0.0f, kBeam - 0.75f * kGrid, side, 0.75f * kGrid));
  const auto bell = Bell();
  if (over() == &size_)
    under_bell_.Draw(g, bell.getCentre(), 0.8f * bell.getHeight(), kGlowworm.withAlpha(0.4f));
  DrawBell(g, {kBellAt, kBeam}, bell.getHeight(), Swing());
}

void Scene::DrawFlock(juce::Graphics& g) const {
  for (const auto& bat : Flock()) {
    const float awake = Awake(bat);
    const auto place = juce::AffineTransform::scale(bat.size).translated(bat.at);
    auto shape = BatPath(awake == 0.0f ? 0.3f : bat.beat);
    shape.applyTransform(place);
    g.setColour(kInk.withAlpha(0.42f + 0.58f * awake));
    g.fillPath(shape);
    // Those that take off have eyes that shine, once they are up.
    if (!bat.flies) continue;
    g.setColour(kGlowworm.withAlpha(0.45f + 0.55f * awake));
    for (float side : {-1.0f, 1.0f})
      g.fillEllipse(
          juce::Rectangle<float>(0.07f * bat.size + 0.8f, 0.07f * bat.size + 0.8f)
              .withCentre(juce::Point<float>(0.035f * side, -0.07f).transformedBy(place)));
  }
}

void Scene::DrawWords(juce::Graphics& g) const {
  auto words = getLocalBounds().toFloat().removeFromBottom(3.5f * kGrid);
  g.setColour(kInk);
  g.fillRect(words);
  words.reduce(2.0f * kGrid, 0.0f);
  g.setColour(backdrop_.theme().ink);
  g.setFont(audio::look::Type());
  g.drawText(Tower(), words, juce::Justification::centredLeft, false);
  g.drawText(Fades(), words, juce::Justification::centredRight, false);
}

}  // namespace belfry
