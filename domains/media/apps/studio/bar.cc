#include "domains/media/apps/studio/bar.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <iterator>
#include <optional>
#include <tuple>
#include <utility>

#include "domains/media/apps/studio/field.h"
#include "domains/media/apps/studio/ruler.h"

namespace studio {
namespace {

namespace look = audio::look;
using look::kGrid;

const juce::Colour kRed = look::kSlate.caps[0].brighter(0.2f);

// In the middle of a key, in a square this wide.
constexpr float kPicture = 11.0f;

audio::Sketch Drawn(std::function<void(juce::Path&, juce::Rectangle<float>)> shape,
                    float line = 0.0f) {  // Or filled.
  return [shape = std::move(shape), line](juce::Graphics& g, juce::Rectangle<int> area) {
    juce::Path path;
    shape(path, area.toFloat().withSizeKeepingCentre(kPicture, kPicture));
    if (line > 0.0f)
      g.strokePath(path, juce::PathStrokeType(line, juce::PathStrokeType::curved,
                                              juce::PathStrokeType::rounded));
    else
      g.fillPath(path);
  };
}
constexpr float kLine = 1.25f;

audio::Sketch Small(const juce::String& text) {
  return [=](juce::Graphics& g, juce::Rectangle<int> area) {
    g.setFont(look::Type(look::kSmall));
    g.drawText(text, area, juce::Justification::centred, false);
  };
}

void Triangle(juce::Path& path, juce::Rectangle<float> area) {
  path.addTriangle(area.getTopLeft(), {area.getRight(), area.getCentreY()}, area.getBottomLeft());
}
void ToTheStart(juce::Path& path, juce::Rectangle<float> area) {
  path.addRectangle(area.removeFromLeft(2.0f));
  path.addTriangle(area.getTopRight(), {area.getX(), area.getCentreY()}, area.getBottomRight());
}
void Circle(juce::Path& path, juce::Rectangle<float> area) { path.addEllipse(area); }
void Square(juce::Path& path, juce::Rectangle<float> area) { path.addRectangle(area.reduced(1)); }

void Metronome(juce::Path& path, juce::Rectangle<float> area) {
  const float x = area.getCentreX();
  path.startNewSubPath(area.getX() + 1, area.getBottom());
  path.lineTo(x - 2.5f, area.getY());
  path.lineTo(x + 2.5f, area.getY());
  path.lineTo(area.getRight() - 1, area.getBottom());
  path.closeSubPath();
  path.startNewSubPath(x, area.getBottom() - 3.5f);
  path.lineTo(area.getRight(), area.getY() + 2.5f);
}

// Round and back to where it began.
void Round(juce::Path& path, juce::Rectangle<float> area) {
  const auto ring = area.expanded(1, 0).withTrimmedTop(2.5f);
  path.addRoundedRectangle(ring, 3.5f);
  const juce::Point tip(ring.getCentreX() + 1.5f, ring.getY());
  path.startNewSubPath(tip.translated(-2.5f, -2.5f));
  path.lineTo(tip);
  path.lineTo(tip.translated(-2.5f, 2.5f));
}

void Piano(juce::Path& path, juce::Rectangle<float> area) {
  const auto keys = area.expanded(2, 0).reduced(0, 0.5f);
  path.addRectangle(keys);
  for (const int each : {1, 2}) {
    const float x = keys.getX() + keys.getWidth() * static_cast<float>(each) / 3;
    path.addRectangle(x - 1.0f, keys.getY(), 2.0f, keys.getHeight() * 0.5f);
    path.startNewSubPath(x, keys.getCentreY());
    path.lineTo(x, keys.getBottom());
  }
}

juce::String TextOf(const engine::Meter& meter) {
  return juce::String(meter.beats) + "/" + juce::String(meter.unit);
}

// Puts `value` where the song begins, instead of what is there.
template <typename Each>
void SetFirst(std::vector<Each>& all, Each value) {
  if (all.empty()) return all.push_back(value);
  const auto first = std::ranges::min(all, {}, &Each::at).at;
  std::ranges::replace(all, first, value, &Each::at);
}

// Of a beat there are some of these, and one more number where a place isn't on one.
constexpr engine::Tick kSixteenth = engine::kTicksPerBeat / 4;

// "3.2" is {3, 2, rest}. Nothing if it isn't up to three such numbers.
std::optional<std::array<int, 3>> Numbers(const juce::String& text, int rest) {
  const auto parts = juce::StringArray::fromTokens(text.trim().replaceCharacter(',', '.'), ".", {});
  constexpr int kMostDigits = 7;
  std::array<int, 3> numbers{rest, rest, rest};
  if (parts.isEmpty() || parts.size() > static_cast<int>(numbers.size())) return {};
  for (int i = 0; i < parts.size(); ++i) {
    const auto& part = parts[i];
    if (part.isEmpty() || part.length() > kMostDigits || !part.containsOnly("0123456789"))
      return {};
    numbers[static_cast<size_t>(i)] = part.getIntValue();
  }
  return numbers;
}

juce::String PlaceOf(const engine::MeterMap& meters, engine::Tick at) {
  const auto bar = meters.BarAt(at);
  return juce::String(bar.number) + "." +
         juce::String((at - bar.start) / engine::MeterMap::TicksPerBeat(meters.At(at)) + 1);
}

// As `PlaceOf`, but exactly.
juce::String FinePlaceOf(const engine::MeterMap& meters, engine::Tick at) {
  const auto into = (at - meters.BarAt(at).start) % engine::MeterMap::TicksPerBeat(meters.At(at));
  const auto place = PlaceOf(meters, at);
  return into < kSixteenth ? place : place + "." + juce::String(into / kSixteenth + 1);
}

// This many bars after that one, or the last that a song can have.
engine::MeterMap::Bar After(const engine::MeterMap& meters, engine::MeterMap::Bar bar, int bars) {
  for (const int number = bar.number + bars; bar.number < number && bar.end < project::kLongest;)
    bar = meters.BarAt(bar.end);
  return bar;
}

std::optional<engine::Tick> TickOf(const engine::MeterMap& meters, const juce::String& text) {
  const auto numbers = Numbers(text, 1);
  if (!numbers || std::ranges::min(*numbers) < 1) return {};
  const auto [number, beats, sixteenths] = *numbers;
  const auto bar = After(meters, meters.BarAt(0), number - 1);
  const auto beat = engine::MeterMap::TicksPerBeat(meters.At(bar.start));
  const auto into = (sixteenths - 1) * kSixteenth;
  const auto at = bar.start + (beats - 1) * beat + into;
  return bar.number == number && into < beat && at < bar.end ? std::optional(at) : std::nullopt;
}

// From `start` to the same place in the bar that is this many later, or to its end if it is
// shorter. Nothing if a song can't have as many.
std::optional<engine::Tick> Along(const engine::MeterMap& meters, engine::Tick start, int bars) {
  const auto first = meters.BarAt(start);
  const auto last = After(meters, first, bars);
  if (last.number < first.number + bars) return {};
  return std::min(last.start + start - first.start, last.end);
}

// In the bars that it goes through, and then the beats and sixteenths that are left.
juce::String LengthOf(const engine::MeterMap& meters, const engine::Loop& loop) {
  int bars = meters.BarAt(loop.end).number - meters.BarAt(loop.start).number;
  if (bars > 0 && Along(meters, loop.start, bars) > loop.end) --bars;
  const auto from = Along(meters, loop.start, bars).value_or(loop.start);
  const auto beat = engine::MeterMap::TicksPerBeat(meters.At(from));
  const auto into = (loop.end - from) % beat;
  juce::String length;
  length << bars << "." << juce::String((loop.end - from) / beat);
  return into < kSixteenth ? length : length + "." + juce::String(into / kSixteenth);
}

std::optional<engine::Tick> EndOf(const engine::MeterMap& meters, engine::Tick start,
                                  const juce::String& length) {
  const auto numbers = Numbers(length, 0);
  if (!numbers) return {};
  const auto [bars, beats, sixteenths] = *numbers;
  const auto from = Along(meters, start, bars);
  if (!from) return {};
  const auto end =
      *from + beats * engine::MeterMap::TicksPerBeat(meters.At(*from)) + sixteenths * kSixteenth;
  return end > start ? std::optional(end) : std::nullopt;
}

}  // namespace

// A click types another, and a drag up or down changes it, finely with Shift.
class Bar::Field final : public juce::Label {
 public:
  struct Of {
    juce::String id, name;
    std::function<juce::String()> shown;
    // As a number. `per_pixel` is how far a drag moves it, and then `nearest` is where it lands.
    std::function<double()> now;
    double per_pixel, finely;
    std::function<double(double)> limit;
    std::function<double(double, bool fine)> nearest;
    std::function<void(double, int group)> set;
    std::function<std::optional<double>(const juce::String&)> typed;
  };

  Field(Session& session, Of of) : session_(session), of_(std::move(of)) {
    setComponentID(of_.id);
    setDescription(of_.name);  // Its title is what it shows.
    setTooltip(of_.name + ": click to type, or drag up and down, finely with Shift");
    setEditable(true);
    setFont(look::Type(look::kSmall));
    setJustificationType(juce::Justification::centred);
    setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
    onEditorShow = [this] { Settle(*getCurrentTextEditor(), *this); };
    onTextChange = [this] {
      if (const auto to = of_.typed(getText())) of_.set(*to, 0);
      Refresh();
    };
  }

  void Refresh() {
    if (!isBeingEdited()) setText(of_.shown(), juce::dontSendNotification);  // Or it would be lost.
  }

 private:
  void mouseDown(const juce::MouseEvent& event) override {
    group_ = 0;
    y_ = event.y;
    to_ = of_.now();
  }
  void mouseDrag(const juce::MouseEvent& event) override {
    if (isBeingEdited() || event.mods.isPopupMenu()) return;
    if (group_ == 0 && std::abs(event.getDistanceFromDragStartY()) < kShake) return;
    if (group_ == 0) group_ = session_.NewGroup();
    const int up = std::exchange(y_, event.y) - event.y;
    if (up == 0) return;
    const bool fine = event.mods.isShiftDown();
    to_ = of_.limit(to_ + up * (fine ? of_.finely : of_.per_pixel));
    of_.set(of_.nearest(to_, fine), group_);
  }

  Session& session_;
  const Of of_;
  int group_ = 0;  // Of the edits of a drag, once it is one.
  int y_ = 0;      // Of the mouse, the last time.
  double to_ = 0;  // Before it is rounded.
};

class Bar::Light final : public juce::Component, public juce::SettableTooltipClient {
 public:
  explicit Light(const Bar& bar) : bar_(bar) { setComponentID("midi in"); }

 private:
  void paint(juce::Graphics& g) override {
    const auto& theme = look::ThemeOf(*this);
    g.setColour(bar_.midi() ? theme.blue : theme.track);
    g.fillEllipse(getLocalBounds().toFloat().withSizeKeepingCentre(kGrid, kGrid));
  }

  const Bar& bar_;
};

class Bar::Status final : public juce::Button {
 public:
  explicit Status(Bar& bar) : Button("Status"), bar_(bar) {
    setComponentID("status");
    setWantsKeyboardFocus(false);  // The keys may be playing notes.
    onClick = [this] {
      bar_.session_.engine().stopped() ? bar_.session_.TurnOn() : bar_.on_settings();
    };
  }

 private:
  void paintButton(juce::Graphics& g, bool highlighted, bool) override {
    const auto& theme = look::ThemeOf(*this);
    const bool wrong = bar_.session_.Alert().isNotEmpty() || bar_.late_ > 0;
    auto area = getLocalBounds();
    const auto gauge =
        area.removeFromBottom(3).removeFromRight(std::min(getWidth(), 15 * kGrid)).toFloat();
    g.setFont(look::Type(look::kSmall));
    g.setColour(wrong ? theme.caps[0].brighter(0.5f) : highlighted ? theme.ink : theme.muted);
    g.drawText(bar_.status_, area, juce::Justification::centredRight, true);
    g.setColour(theme.track);
    g.fillRect(gauge);
    g.setColour(bar_.load_ >= 0.8f ? theme.caps[0] : theme.blue);
    g.fillRect(gauge.withWidth(gauge.getWidth() * std::min(bar_.load_, 1.0f)));
  }

  Bar& bar_;
};

std::unique_ptr<Bar::Field> Bar::TempoField() {
  return std::make_unique<Field>(
      session_, Field::Of{.id = "tempo",
                          .name = "Tempo",
                          .shown = [this] { return juce::String(BeatsPerMinute()); },
                          .now = [this] { return BeatsPerMinute(); },
                          .per_pixel = 0.5,
                          .finely = 0.05,
                          .limit =
                              [](double to) {
                                return std::clamp(to, engine::TempoMap::kSlowest,
                                                  engine::TempoMap::kFastest);
                              },
                          .nearest =
                              [](double to, bool fine) {
                                const double step = fine ? 0.1 : 0.5;
                                return std::round(to / step) * step;
                              },
                          .set = [this](double to, int group) { SetTempo(to, group); },
                          .typed = [](const juce::String& text) -> std::optional<double> {
                            const double to = text.replaceCharacter(',', '.').getDoubleValue();
                            return to > 0 ? std::optional(to) : std::nullopt;
                          }});
}

std::unique_ptr<Bar::Field> Bar::LoopStart() {
  const auto meters = [this] { return engine::MeterMap(session_.song().meters); };
  return std::make_unique<Field>(
      session_,
      Field::Of{.id = "loop start",
                .name = "Loop Start",
                .shown =
                    [this, meters] {
                      const auto& loop = session_.song().loop;
                      return loop ? FinePlaceOf(meters(), loop->start) : juce::String("-");
                    },
                .now = [this] { return static_cast<double>(Loop().start); },
                .per_pixel = static_cast<double>(engine::kTicksPerBeat) / kPixelsPerBeat,
                .finely = static_cast<double>(engine::kTicksPerBeat) / kPixelsPerBeat / 4,
                .limit =
                    [this](double to) {
                      const auto loop = Loop();
                      return std::clamp(
                          to, 0.0,
                          static_cast<double>(project::kLongest - (loop.end - loop.start)));
                    },
                .nearest =
                    [meters](double to, bool fine) {
                      return static_cast<double>(Snap(meters(), to, fine ? kSixteenth : 0));
                    },
                .set =
                    [this](double to, int group) {
                      const auto loop = Loop();
                      const auto start = static_cast<engine::Tick>(to);
                      SetLoop("Move Loop", {start, start + loop.end - loop.start}, group);
                    },
                .typed = [meters](const juce::String& text) -> std::optional<double> {
                  const auto at = TickOf(meters(), text);
                  return at ? std::optional(static_cast<double>(*at)) : std::nullopt;
                }});
}

std::unique_ptr<Bar::Field> Bar::LoopLength() {
  const auto meters = [this] { return engine::MeterMap(session_.song().meters); };
  return std::make_unique<Field>(
      session_,
      Field::Of{.id = "loop length",
                .name = "Loop Length",
                .shown =
                    [this, meters] {
                      const auto& loop = session_.song().loop;
                      return loop ? LengthOf(meters(), *loop) : juce::String("-");
                    },
                .now = [this] { return static_cast<double>(Loop().end); },
                .per_pixel = static_cast<double>(engine::kTicksPerBeat) / kPixelsPerBeat,
                .finely = static_cast<double>(engine::kTicksPerBeat) / kPixelsPerBeat / 4,
                .limit =
                    [this](double to) {
                      return std::clamp(to, static_cast<double>(Loop().start),
                                        static_cast<double>(project::kLongest));
                    },
                .nearest =
                    [this, meters](double to, bool fine) {
                      const auto start = Loop().start;
                      const auto least =
                          fine ? kSixteenth : engine::MeterMap::TicksPerBeat(meters().At(start));
                      return static_cast<double>(
                          std::max(start + least, Snap(meters(), to, fine ? kSixteenth : 0)));
                    },
                .set =
                    [this](double to, int group) {
                      SetLoop("Resize Loop", {Loop().start, static_cast<engine::Tick>(to)}, group);
                    },
                .typed = [this, meters](const juce::String& text) -> std::optional<double> {
                  const auto end = EndOf(meters(), Loop().start, text);
                  return end ? std::optional(static_cast<double>(*end)) : std::nullopt;
                }});
}

Bar::Bar(Session& session, Transport& transport)
    : session_(session),
      transport_(transport),
      tap_("tap", "Tap Tempo", Small("Tap"),
           [this] { Tap(juce::Time::getMillisecondCounterHiRes()); }),
      meter_(
          "meter", "Time Signature",
          [this](juce::Graphics& g, juce::Rectangle<int> area) { Small(meter_text_)(g, area); },
          [this] {
            Meters().showMenuAsync(juce::PopupMenu::Options().withTargetComponent(meter_));
          }),
      click_("metronome", "Metronome", Drawn(Metronome, kLine),
             [this] { session_.SetMetronome(!session_.metronome()); }),
      count_("count in", "Count-In", Small("1234"),
             [this] { transport_.SetCountsIn(!transport_.counts_in()); }),
      start_("to start", "Return to Start", Drawn(ToTheStart), [this] { transport_.GoTo(0); }),
      play_("play", "Play", Drawn(Triangle), [this] { transport_.Toggle(); }),
      stop_("stop", "Stop", Drawn(Square),
            [this] { transport_.playing() ? transport_.Stop() : transport_.GoTo(0); }),
      record_(
          "record", "Record",
          [this](juce::Graphics& g, juce::Rectangle<int> area) {
            if (!record_.getToggleState()) g.setColour(kRed);
            Drawn(Circle)(g, area);
          },
          [this] { transport_.Record(); }),
      loop_("loop", "Loop", Drawn(Round, kLine),
            [this] { transport_.SetLooping(!transport_.looping()); }),
      types_("computer keyboard", "Computer MIDI Keyboard", Drawn(Piano, 1.0f),
             [this] {
               SetTypes(!types_.getToggleState());
               on_types(types_.getToggleState());
             }),
      tempo_(TempoField()),
      loop_start_(LoopStart()),
      loop_length_(LoopLength()),
      light_(std::make_unique<Light>(*this)),
      state_(std::make_unique<Status>(*this)) {
  setComponentID("bar");
  for (juce::Component* const each : std::initializer_list<juce::Component*>{
           tempo_.get(), &tap_, &meter_, &click_, &count_, &start_, &play_, &stop_, &record_,
           &loop_, loop_start_.get(), loop_length_.get(), &types_, light_.get(), state_.get()})
    addAndMakeVisible(*each);
  for (auto* const each : {&play_, &record_, &loop_, &click_, &count_, &types_})
    each->setToggleable(true);
  for (auto* const each :
       {&tap_, &meter_, &click_, &count_, &start_, &play_, &stop_, &record_, &loop_, &types_})
    each->setTooltip(each->getName());
  // In one piece, for what is used together.
  const auto join = [](std::initializer_list<juce::Button*> keys) {
    for (auto* const each : keys)
      each->setConnectedEdges(
          (each == *keys.begin() ? 0 : juce::Button::ConnectedOnLeft) |
          (each == *std::prev(keys.end()) ? 0 : juce::Button::ConnectedOnRight));
  };
  join({&tap_, &meter_});
  join({&click_, &count_});
  join({&start_, &play_, &stop_, &record_});
  SetTypes(true);
  Refresh();
}

Bar::~Bar() = default;

juce::Label& Bar::tempo() { return *tempo_; }

double Bar::BeatsPerMinute() const {
  return engine::TempoMap(session_.song().tempo).stretches()[0].bpm;
}

engine::Loop Bar::Loop() const { return session_.song().loop.value_or(transport_.Around()); }

void Bar::Refresh() {
  const auto light = [](audio::Key& key, bool on) {
    key.setToggleState(on, juce::dontSendNotification);
  };
  light(play_, transport_.playing());
  light(record_, transport_.recording());
  light(loop_, transport_.looping());
  light(click_, session_.metronome());
  light(count_, transport_.counts_in());
  const auto meter = TextOf(engine::MeterMap(session_.song().meters).At(0));
  if (std::exchange(meter_text_, meter) != meter) meter_.repaint();
  for (const auto& each : {tempo_.get(), loop_start_.get(), loop_length_.get()}) each->Refresh();
  ShowStatus();
  ShowPlace();
}

void Bar::Tick() {
  constexpr int kLit = 4, kBetweenLoads = 15, kSaysSo = 10;
  const bool lit = midi();
  midi_ = session_.engine().TakeReceived() ? kLit : std::max(0, midi_ - 1);
  if (midi() != lit) light_->repaint();
  if (++ticks_ % kBetweenLoads == 0) {  // Any faster and it couldn't be read.
    load_ = session_.engine().TakeLoad();
    late_ = session_.engine().TakeLacked() ? kSaysSo : std::max(0, late_ - 1);
    ShowStatus();
  }
  ShowPlace();
}

void Bar::ShowPlace() {
  juce::String place, time;
  const double at = transport_.position();
  if (const int count = transport_.count(); count > 0)
    place = "-" + juce::String(count);
  else
    place = PlaceOf(engine::MeterMap(session_.song().meters), static_cast<engine::Tick>(at));
  const auto tenths = static_cast<int>(
      std::floor(engine::TempoMap(session_.song().tempo).SecondsAt(at) * 10 + 1e-6));
  time << tenths / 600 << ":" << juce::String(tenths / 10 % 60).paddedLeft('0', 2) << "."
       << tenths % 10;
  const bool red = transport_.recording();
  if (std::tie(place, time, red) == std::tie(place_, time_, red_)) return;
  place_ = place;
  time_ = time;
  red_ = red;
  repaint(where_);
}

void Bar::ShowStatus() {
  const auto& devices = session_.engine().devices();
  const auto alert = session_.Alert();
  juce::String status = alert;
  if (alert.isEmpty() && devices.playing.isEmpty())
    status = "No audio output";
  else if (alert.isEmpty() && late_ > 0)
    status = "Can't read audio in time";
  else if (alert.isEmpty())
    status << "CPU " << juce::roundToInt(load_ * 100) << "%  " << juce::String(devices.rate / 1000)
           << " kHz";
  // Not the load, as a tooltip waits until it has been the same for a while.
  const auto output = devices.playing.isEmpty() ? "No audio output" : "Output: " + devices.playing;
  state_->setTooltip(session_.engine().stopped() ? alert + ". Click to restart."
                                                 : (alert.isEmpty() ? "" : alert + ". ") + output +
                                                       ". Click for settings.");
  if (std::exchange(status_, status) != status) {
    state_->setTitle(status);
    state_->repaint();
  }
  juce::StringArray keyboards;
  for (const auto& each : devices.inputs)
    if (each.on && each.open > 0) keyboards.add(each.name);
  light_->setTooltip("MIDI In: " +
                     (keyboards.isEmpty() ? "no keyboard" : keyboards.joinIntoString(", ")));
}

void Bar::SetTypes(bool on) { types_.setToggleState(on, juce::dontSendNotification); }

void Bar::Tap(double at) {
  constexpr double kPause = 2000;
  constexpr size_t kMost = 8;
  if (taps_.empty() || at - taps_.back() > kPause) {
    taps_.clear();
    taps_group_ = session_.NewGroup();
  }
  taps_.push_back(at);
  if (taps_.size() > kMost) taps_.erase(taps_.begin());
  if (taps_.size() < 2 || at <= taps_.front()) return;
  const double bpm = 60'000.0 * static_cast<double>(taps_.size() - 1) / (at - taps_.front());
  SetTempo(std::round(bpm * 10) / 10, taps_group_);
}

void Bar::SetTempo(double to, int group) {
  session_.Edit(
      "Change Tempo",
      [bpm = std::clamp(to, engine::TempoMap::kSlowest, engine::TempoMap::kFastest)](auto& song) {
        SetFirst(song.tempo, engine::Tempo{0, bpm});
      },
      group);
  Refresh();
}

void Bar::SetLoop(const juce::String& what, engine::Loop to, int group) {
  if (to.end <= project::kLongest) session_.Edit(what, [to](auto& song) { song.loop = to; }, group);
  Refresh();
}

juce::PopupMenu Bar::Meters() {
  constexpr std::array<engine::Meter, 8> kMeters{
      {{0, 2, 4}, {0, 3, 4}, {0, 4, 4}, {0, 5, 4}, {0, 6, 8}, {0, 7, 8}, {0, 9, 8}, {0, 12, 8}}};
  juce::PopupMenu menu;
  for (const auto& each : kMeters)
    menu.addItem(TextOf(each), true, TextOf(each) == meter_text_, [this, each] {
      session_.Edit("Change Time Signature", [each](auto& song) { SetFirst(song.meters, each); });
    });
  return menu;
}

void Bar::paint(juce::Graphics& g) {
  const auto& theme = look::ThemeOf(*this);
  g.setColour(theme.well);
  for (const auto& each :
       {tempo_->getBounds(), loop_start_->getBounds(), loop_length_->getBounds(), where_})
    g.fillRoundedRectangle(each.toFloat(), 3.0f);
  g.setFont(look::Type(look::kSmall));
  auto area = where_;
  g.setColour(red_ ? theme.caps[0].brighter(0.5f) : theme.ink);
  g.drawText(place_, area.removeFromLeft(area.getWidth() / 2), juce::Justification::centred, false);
  g.setColour(theme.muted);
  g.drawText(time_, area, juce::Justification::centred, false);
}

void Bar::resized() {
  constexpr int kGap = kGrid / 4;
  auto area = getLocalBounds().withSizeKeepingCentre(getWidth(), 3 * kGrid);
  int x = 0;
  const auto next = [&](int width) {
    return area.withX(std::exchange(x, x + width * kGrid)).withWidth(width * kGrid);
  };
  const auto put = [&](juce::Component& each, int width) { each.setBounds(next(width)); };
  put(*tempo_, 6);
  x += kGap;
  put(tap_, 4);
  put(meter_, 5);
  x += kGrid;
  put(click_, 4);
  put(count_, 5);
  x += kGrid;
  put(types_, 4);
  put(*light_, 2);
  // In the middle, if what is before it leaves room.
  constexpr int kMiddle = 50 * kGrid;
  x = std::max(x + kGrid, (getWidth() - kMiddle) / 2 / kGrid * kGrid);
  put(start_, 4);
  put(play_, 5);
  put(stop_, 4);
  put(record_, 4);
  x += kGrid;
  where_ = next(16);
  x += kGrid;
  put(loop_, 4);
  x += kGap;
  put(*loop_start_, 6);
  x += kGap;
  put(*loop_length_, 5);
  state_->setBounds(area.withLeft(x + 2 * kGrid));
}

}  // namespace studio
