#include "domains/media/apps/moonquake/scope.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <utility>

#include "domains/media/libs/audio/plugin/parameters.h"
#include "domains/media/libs/audio/ui/look.h"

namespace moonquake {
namespace {

using audio::look::kGrid;

constexpr float kRate = 48000.0f;  // The picture's own, whatever the host's.
constexpr float kLowHz = 20.0f;
constexpr float kHighHz = 16000.0f;
constexpr float kReach = 1.75f * kGrid;  // Of a corner, for the mouse.

// Where on its curve a bend is, from the start of the fall to its end.
constexpr float kBend = 0.25f;

// The paper's lengths.
constexpr std::array kLengths{0.04f, 0.1f, 0.2f, 0.4f, 0.6f, 0.8f, 1.2f, 1.6f, 2.4f, 4.0f, 6.0f};

float LengthFor(const Patch& patch) {
  const float needed = Length(patch) / 0.85f;  // With room to pull the end further.
  const auto* const length = std::ranges::lower_bound(kLengths, needed);
  return length == kLengths.end() ? kLengths.back() : *length;
}

// Where the pitch curve does.
float PitchEnd(const Patch& patch) { return std::max(BodyLength(patch), patch.drop_s); }

// Without a dip only the corner that makes one is there.
bool Shown(Scope::Corner corner, const Patch& patch) {
  return patch.dip_s > 0.0f || (corner != Scope::kStart && corner != Scope::kRisen);
}

}  // namespace

Scope::Scope(juce::AudioProcessorValueTreeState& state, const Struck& struck, const Inks& inks)
    : reader_(state), struck_(struck), inks_(inks), seen_(Now()) {
  setComponentID("scope");
  setMouseCursor(juce::MouseCursor::DraggingHandCursor);
  for (const auto& dial : kDials) {
    auto& parameter = *state.getParameter(dial.id);
    settings_.push_back(
        std::unique_ptr<Setting>(new Setting{parameter, dial.value, {parameter, [](float) {}}}));
  }
  startTimerHz(30);  // It repaints from there alone, as a long kick takes a while to play.
}

Scope::~Scope() { LetGo(); }

void Scope::timerCallback() {
  const Played now = Now();
  const float seconds = struck_.seconds;
  if (now != seen_ || seconds != seen_seconds_) repaint();
  seen_ = now;
  seen_seconds_ = seconds;
}

float Scope::seconds() const { return held_ ? held_->seconds : LengthFor(reader_.Read()); }

Scope::Played Scope::Now() const {
  Played now{reader_.Read(), struck_.hit(), seconds()};
  if (!now.patch.key_track) now.hit.note = kRoot;  // They are all the same.
  return now;
}

juce::Rectangle<float> Scope::Plot() const {
  return getLocalBounds().withTrimmedBottom(kRuler).reduced(kMargin, kGrid).toFloat();
}

float Scope::Across(float at) const {
  const auto plot = Plot();
  return plot.getX() + plot.getWidth() * std::sqrt(std::min(at / seconds(), 1.0f));
}

float Scope::When(float across) const {
  const float along = (across - Plot().getX()) / Plot().getWidth();
  return along * along * seconds();
}

float Scope::Pitch(float hz) const {
  const auto plot = Plot();
  const float up = std::log(hz / kLowHz) / std::log(kHighHz / kLowHz);
  return plot.getBottom() - plot.getHeight() * std::clamp(up, 0.0f, 1.0f);
}

float Scope::Swing(float level) const {
  const auto plot = Plot();
  return plot.getCentreY() - level * plot.getHeight() / 2.0f;
}

juce::Point<float> Scope::At(Corner corner) const { return Place(corner, reader_.Read()); }

juce::Point<float> Scope::Place(Corner corner, const Patch& patch) const {
  const Hit hit = struck_.hit();
  const auto on_pitch = [&](float at) {
    return juce::Point<float>(Across(at), Pitch(Hertz(patch, hit, at)));
  };
  const auto on_loudness = [&](float at) {
    return juce::Point<float>(Across(at), Swing(Gain(patch.level_db) * Loudness(patch, hit, at)));
  };
  switch (corner) {
    case kDrop:
      return on_pitch(0.0f);
    case kDropBend:
      return on_pitch(kBend * patch.drop_s);
    case kLanding:
      return on_pitch(patch.drop_s);
    case kTail:
      return on_pitch(PitchEnd(patch));
    case kPeak:
      return on_loudness(DecayStart(patch));
    case kDecayBend:
      return on_loudness(DecayStart(patch) + kBend * patch.decay_s);
    case kEnd:
      return on_loudness(BodyLength(patch));
    case kDip:
      return on_loudness(patch.attack_s + patch.dip_s);
    case kStart:
      return on_loudness(patch.attack_s);
    case kRisen:
      return on_loudness(patch.attack_s + DipLength(patch));
  }
  return {};
}

Scope::Moves Scope::MovedBy(Corner corner) const {
  const auto of = [&](float Patch::*value) {
    return std::ranges::find_if(settings_, [&](const auto& each) { return each->value == value; })
        ->get();
  };
  switch (corner) {
    case kDrop:
      return {nullptr, of(&Patch::drop_semitones)};
    case kDropBend:
      return {nullptr, of(&Patch::drop_curve)};
    case kLanding:
      return {of(&Patch::drop_s), of(&Patch::tune_hz)};
    case kTail:
      return {nullptr, of(&Patch::tail_semitones)};
    case kPeak:
      return {of(&Patch::hold_s), of(&Patch::level_db)};
    case kDecayBend:
      return {nullptr, of(&Patch::decay_curve)};
    case kEnd:
      return {of(&Patch::decay_s), nullptr};
    case kDip:
      return {of(&Patch::dip_s), of(&Patch::dip)};
    case kStart:
      return {nullptr, of(&Patch::start)};
    case kRisen:
      return {of(&Patch::rise_s), nullptr};
  }
  return {};
}

std::optional<Scope::Corner> Scope::Under(juce::Point<int> at) const {
  std::optional<Corner> nearest;
  const Patch patch = reader_.Read();
  float least = kReach;
  for (int i = 0; i < kCorners; ++i) {
    const auto corner = static_cast<Corner>(i);
    if (!Shown(corner, patch)) continue;
    const float away = Place(corner, patch).getDistanceFrom(at.toFloat());
    if (away >= least) continue;
    least = away;
    nearest = corner;
  }
  return nearest;
}

bool Scope::hitTest(int x, int y) { return Under({x, y}).has_value(); }

void Scope::mouseMove(const juce::MouseEvent& event) {
  if (held_) return;
  over_ = Under(event.getPosition());
  Tell();
  repaint();
}

void Scope::mouseExit(const juce::MouseEvent&) {
  if (held_) return;
  over_.reset();
  Tell();
  repaint();
}

void Scope::mouseDown(const juce::MouseEvent& event) {
  if (held_) return;
  over_ = Under(event.getPosition());
  if (!over_) return;
  held_ = {*over_, event.source, At(*over_) - event.position, seconds()};
  const auto [across, up] = MovedBy(*over_);
  for (Setting* setting : {across, up})
    if (setting != nullptr) setting->attachment.beginGesture();
}

void Scope::mouseDrag(const juce::MouseEvent& event) {
  if (!held_ || event.source != held_->by) return;
  const auto to = Plot().getConstrainedPoint(event.position + held_->grip);
  const auto [across, up] = MovedBy(held_->corner);
  Bring(held_->corner, across, &juce::Point<float>::x, to.x);
  Bring(held_->corner, up, &juce::Point<float>::y, to.y);
  Tell();
}

void Scope::mouseUp(const juce::MouseEvent& event) {
  if (!held_ || event.source != held_->by) return;
  LetGo();
  mouseMove(event);
}

void Scope::LetGo() {
  if (!held_) return;
  const auto [across, up] = MovedBy(held_->corner);
  for (Setting* setting : {across, up})
    if (setting != nullptr) setting->attachment.endGesture();
  held_.reset();
}

void Scope::mouseDoubleClick(const juce::MouseEvent& event) {
  if (held_) return;
  const auto corner = Under(event.getPosition());
  if (!corner) return;
  const auto [across, up] = MovedBy(*corner);
  for (Setting* setting : {across, up})
    if (setting != nullptr)
      setting->attachment.setValueAsCompleteGesture(
          setting->parameter.convertFrom0to1(setting->parameter.getDefaultValue()));
  mouseMove(event);
}

void Scope::Bring(Corner corner, Setting* setting, float juce::Point<float>::*axis, float target) {
  if (setting == nullptr) return;
  Patch patch = reader_.Read();
  // It is there, and where the curve is flat, so it is with other settings.
  if (std::abs(Place(corner, patch).*axis - target) < 0.5f) return;
  const auto place = [&](float along) {
    patch.*setting->value = setting->parameter.convertFrom0to1(along);
    return Place(corner, patch).*axis;
  };
  float low = 0.0f, high = 1.0f;
  const float start = place(low), end = place(high);
  if (start == end) return;  // It doesn't matter just now, as a curve's with nothing to fall.
  for (int i = 0; i < 20; ++i) {
    const float middle = (low + high) / 2.0f;
    ((place(middle) < target) == (start < end) ? low : high) = middle;
  }
  const float along = low == 0.0f ? 0.0f : high;  // Either end exactly.
  setting->attachment.setValueAsPartOfGesture(setting->parameter.convertFrom0to1(along));
}

void Scope::Tell() {
  if (!over_) return on_hint({});
  const auto [across, up] = MovedBy(*over_);
  juce::StringArray says;
  for (const Setting* setting : {across, up})
    if (setting != nullptr)
      says.add(setting->parameter.getName(32) + " " + setting->parameter.getCurrentValueAsText());
  const char* const drag = across == nullptr ? "drag \u2195"
                           : up == nullptr   ? "drag \u2194"
                                             : "drag";
  says.add(juce::CharPointer_UTF8(drag));
  says.add("double-click to reset");
  on_hint(says.joinIntoString(juce::CharPointer_UTF8(" \u00b7 ")));
}

std::vector<Scope::Tag> Scope::Tags() const {
  const Patch patch = reader_.Read();
  const auto paper = getLocalBounds().withTrimmedBottom(kRuler);
  std::vector<Tag> tags;
  const auto add = [&](Corner corner, float at) {
    Tag tag{PitchName(Hertz(patch, struck_.hit(), at)), {}};
    const float width =
        juce::GlyphArrangement::getStringWidth(juce::Font(audio::look::Type()), tag.text);
    const auto beside = Place(corner, patch).toInt().translated(kGrid, -3 * kGrid);
    tag.area = juce::Rectangle<int>(static_cast<int>(std::ceil(width)) + kGrid, 2 * kGrid)
                   .withPosition(beside)
                   .constrainedWithin(paper);
    if (std::ranges::none_of(tags,
                             [&](const Tag& other) { return other.area.intersects(tag.area); }))
      tags.push_back(std::move(tag));
  };
  add(kDrop, 0.0f);
  add(kLanding, patch.drop_s);
  if (patch.tail_semitones != 0.0f) add(kTail, PitchEnd(patch));
  return tags;
}

std::vector<juce::Range<float>> Scope::Trace() const {
  auto trace = Play(Now());
  const float gain = Gain(reader_.Read().level_db);
  for (auto& range : trace) range = {gain * range.getStart(), gain * range.getEnd()};
  return trace;
}

std::vector<juce::Range<float>> Scope::Play(const Played& what) const {
  std::vector<juce::Range<float>> trace(static_cast<size_t>(Plot().getWidth()));
  Patch patch = what.patch;
  patch.level_db = 0.0f;
  Kick kick;
  kick.Prepare(kRate);
  kick.Strike(patch, what.hit);
  const auto samples = static_cast<double>(juce::roundToInt(what.seconds * kRate));
  int played = 0;
  float last = 0.0f;
  for (size_t i = 0; i < trace.size(); ++i) {
    float low = 0.0f, high = 0.0f;
    if (i > 0) low = high = last;  // To join up with the one before.
    const double along = static_cast<double>(i + 1) / static_cast<double>(trace.size());
    for (bool first = i == 0; played < std::ceil(along * along * samples); ++played) {
      last = kick.Next(0.0f);
      low = first ? last : std::min(low, last);
      high = first ? last : std::max(high, last);
      first = false;
    }
    trace[i] = {low, high};
  }
  return trace;
}

void Scope::paint(juce::Graphics& g) {
  const Patch patch = reader_.Read();
  Played now = Now();
  now.patch.level_db = 0.0f;
  if (now != played_) {
    trace_ = Play(now);
    played_ = now;
  }
  g.fillAll(inks_.paper);
  DrawRuler(g);
  DrawTrace(g, patch);
  DrawCurves(g, patch);
  if (const float at = struck_.seconds; at >= 0.0f && at <= seconds()) {
    g.setColour(inks_.text);
    g.fillRect(Across(at) - 0.75f, 0.0f, 1.5f, Plot().getBottom());
  }
}

void Scope::DrawRuler(juce::Graphics& g) const {
  const auto plot = Plot();
  g.setFont(audio::look::Type());
  float labelled = plot.getRight() + kGrid;  // As far left as there is a time.
  // From the end, by thousands, hundreds, tens and ones of milliseconds.
  for (int decade = 1000; decade > 0; decade /= 10) {
    for (int count = 9; count > 0; --count) {
      const float at = static_cast<float>(count * decade) / 1000.0f;
      if (at > seconds()) continue;
      const float x = Across(at);
      const bool main = count == 1 || count == 2 || count == 5;
      g.setColour(inks_.line.withMultipliedAlpha(main ? 1.0f : 0.5f));
      g.fillRect(x - 0.5f, 0.0f, 1.0f, plot.getBottom() + kGrid / 2.0f);
      constexpr float kWidth = 7.0f * kGrid;
      if (!main || x + kWidth / 2.0f > labelled) continue;
      labelled = x - kWidth / 2.0f;
      g.setColour(inks_.text);
      g.drawText(audio::kSeconds.format(at, 0),
                 juce::Rectangle<float>(kWidth, 2.0f * kGrid)
                     .withCentre({x, static_cast<float>(getHeight()) - kRuler / 2.0f}),
                 juce::Justification::centred, false);
    }
  }
  for (float level : {-1.0f, -0.5f, 0.0f, 0.5f, 1.0f}) {
    g.setColour(inks_.line.withMultipliedAlpha(level == 0.0f ? 1.0f : 0.5f));
    g.fillRect(0.0f, Swing(level) - 0.5f, static_cast<float>(getWidth()), 1.0f);
  }
}

void Scope::DrawTrace(juce::Graphics& g, const Patch& patch) const {
  const float left = Plot().getX();
  const float gain = Gain(patch.level_db);
  const auto count = trace_.size();
  // The part up to column `end`, from column `start`.
  const auto draw = [&](size_t start, size_t end, juce::Colour colour) {
    if (start >= end) return;
    juce::Path path;
    const auto x = [&](size_t i) { return left + static_cast<float>(i) + 0.5f; };
    // Filled in from the middle.
    path.startNewSubPath(x(start), Swing(0.0f) - 0.5f);
    for (size_t i = start; i < end; ++i)
      path.lineTo(x(i), Swing(gain * std::max(trace_[i].getEnd(), 0.0f)) - 0.5f);
    for (size_t i = end; i-- > start;)
      path.lineTo(x(i), Swing(gain * std::min(trace_[i].getStart(), 0.0f)) + 0.5f);
    path.closeSubPath();
    g.setColour(colour);
    g.fillPath(path);
  };
  const auto column = [&](float at) {
    return std::min(count, static_cast<size_t>(std::ceil(std::max(Across(at) - left, 0.0f))));
  };
  const size_t click = patch.click > 0.0f ? column(patch.click_s) : 0;
  const size_t end = column(Length(patch));
  draw(click > 0 ? click - 1 : 0, end, inks_.trace);  // Up to it, with no gap.
  draw(0, click, inks_.click);
}

void Scope::DrawCurves(juce::Graphics& g, const Patch& patch) const {
  const Hit hit = struck_.hit();
  const float body = BodyLength(patch);
  const float gain = Gain(patch.level_db);
  // A line through `down` at every place up to `last`.
  const auto curve = [&](float last, const auto& down) {
    juce::Path path;
    const float start = Plot().getX(), end = Across(last);
    path.startNewSubPath(start, down(0.0f));
    for (float x = start + 1.0f; x < end; x += 1.0f) path.lineTo(x, down(When(x)));
    path.lineTo(end, down(last));
    return path;
  };
  const auto stroke = [&](const juce::Path& path, juce::Colour colour, float width) {
    g.setColour(colour);
    g.strokePath(path, juce::PathStrokeType(width, juce::PathStrokeType::curved));
  };
  stroke(curve(body, [&](float at) { return Swing(-gain * Loudness(patch, hit, at)); }),
         inks_.loudness.withAlpha(0.35f), 1.0f);
  stroke(curve(body, [&](float at) { return Swing(gain * Loudness(patch, hit, at)); }),
         inks_.loudness, 2.0f);
  stroke(curve(PitchEnd(patch), [&](float at) { return Pitch(Hertz(patch, hit, at)); }),
         inks_.pitch, 2.0f);
  g.setFont(audio::look::Type());
  for (const auto& tag : Tags()) {
    g.setColour(inks_.paper.withAlpha(0.85f));
    g.fillRoundedRectangle(tag.area.toFloat(), 4.0f);
    g.setColour(inks_.pitch);
    g.drawText(tag.text, tag.area, juce::Justification::centred, false);
  }
  for (int i = 0; i < kCorners; ++i) {
    const auto corner = static_cast<Corner>(i);
    if (!Shown(corner, patch)) continue;
    const bool over = over_ == corner;
    const float size = over ? 13.0f : 10.0f;
    const auto dot = juce::Rectangle<float>(size, size).withCentre(Place(corner, patch));
    g.setColour(corner <= kTail ? inks_.pitch : inks_.loudness);
    g.fillEllipse(dot);
    g.setColour(over ? inks_.text : inks_.paper);
    g.drawEllipse(dot, 1.5f);
  }
}

}  // namespace moonquake
