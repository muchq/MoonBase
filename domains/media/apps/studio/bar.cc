#include "domains/media/apps/studio/bar.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <initializer_list>
#include <utility>

#include "domains/media/apps/studio/field.h"
#include "domains/media/apps/studio/ruler.h"

namespace studio {
namespace {

using audio::look::kGrid;

// Filled, in the middle of a key.
audio::Sketch Filled(std::function<void(juce::Path&, juce::Rectangle<float>)> shape) {
  return [shape = std::move(shape)](juce::Graphics& g, juce::Rectangle<int> area) {
    juce::Path path;
    shape(path, area.toFloat().withSizeKeepingCentre(1.75f * kGrid, 1.75f * kGrid));
    g.fillPath(path);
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

}  // namespace

// A click types another, and a drag up or down changes it, finely with Shift.
class Bar::Tempo final : public juce::Label {
 public:
  explicit Tempo(Bar& bar) : bar_(bar) {
    setComponentID("tempo");
    setDescription("Tempo");  // Its title is what it shows.
    setTooltip("Tempo: click to type, or drag up and down, finely with Shift");
    setEditable(true);
    setFont(audio::look::Type());
    setJustificationType(juce::Justification::centredRight);
    setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
    onEditorShow = [this] { Settle(*getCurrentTextEditor(), *this); };
    onTextChange = [this] { bar_.SetTempo(getText().replaceCharacter(',', '.').getDoubleValue()); };
  }

 private:
  static constexpr double kPerPixel = 0.5, kFinely = 0.05;

  void mouseDown(const juce::MouseEvent& event) override {
    group_ = 0;
    y_ = event.y;
    to_ = bar_.BeatsPerMinute();
  }
  void mouseDrag(const juce::MouseEvent& event) override {
    if (isBeingEdited() || event.mods.isPopupMenu()) return;
    if (group_ == 0 && std::abs(event.getDistanceFromDragStartY()) < kShake) return;
    if (group_ == 0) group_ = bar_.session_.NewGroup();
    const int up = std::exchange(y_, event.y) - event.y;
    if (up == 0) return;
    const bool fine = event.mods.isShiftDown();
    to_ = std::clamp(to_ + up * (fine ? kFinely : kPerPixel), engine::TempoMap::kSlowest,
                     engine::TempoMap::kFastest);
    const double step = fine ? 0.1 : 0.5;
    bar_.SetTempo(std::round(to_ / step) * step, group_);
  }

  Bar& bar_;
  int group_ = 0;  // Of the edits of a drag, once it is one.
  int y_ = 0;      // Of the mouse, the last time.
  double to_ = 0;  // Before it is rounded.
};

Bar::Bar(Session& session, Transport& transport)
    : session_(session),
      transport_(transport),
      start_("to start", "Return to Start", Filled(ToTheStart), [this] { transport_.GoTo(0); }),
      play_("play", "Play", Filled(Triangle), [this] { transport_.Toggle(); }),
      record_("record", "Record", Filled(Circle), [this] { transport_.Record(); }),
      loop_("loop", "Loop", audio::Words("Loop"),
            [this] { transport_.SetLooping(!transport_.looping()); }),
      click_("metronome", "Metronome", audio::Words("Metronome"),
             [this] { session_.SetMetronome(!session_.metronome()); }),
      count_("count in", "Count-In", audio::Words("Count-In"),
             [this] { transport_.SetCountsIn(!transport_.counts_in()); }),
      meter_("meter", "Time Signature", audio::Showing(time_),
             [this] {
               Meters().showMenuAsync(juce::PopupMenu::Options().withTargetComponent(meter_));
             }),
      tempo_(std::make_unique<Tempo>(*this)) {
  setComponentID("bar");
  for (juce::Component* const each : std::initializer_list<juce::Component*>{
           &start_, &play_, &record_, &loop_, &click_, &count_, tempo_.get(), &meter_})
    addAndMakeVisible(*each);
  for (auto* const each : {&play_, &record_, &loop_, &click_, &count_}) each->setToggleable(true);
  for (auto* const each : {&start_, &play_, &record_, &loop_, &click_, &count_, &meter_})
    each->setTooltip(each->getName());
  Refresh();
}

Bar::~Bar() = default;

juce::Label& Bar::tempo() { return *tempo_; }

double Bar::BeatsPerMinute() const {
  return engine::TempoMap(session_.song().tempo).stretches()[0].bpm;
}

void Bar::Refresh() {
  const auto light = [](audio::Key& key, bool on) {
    key.setToggleState(on, juce::dontSendNotification);
  };
  light(play_, transport_.playing());
  light(record_, transport_.recording());
  light(loop_, transport_.looping());
  light(click_, session_.metronome());
  light(count_, transport_.counts_in());
  time_ = TextOf(engine::MeterMap(session_.song().meters).At(0));
  if (!tempo_->isBeingEdited())  // Or that would be lost.
    tempo_->setText(juce::String(BeatsPerMinute()), juce::dontSendNotification);
  meter_.repaint();
  Tick();
}

void Bar::Tick() {
  juce::String place;
  if (const int count = transport_.count(); count > 0) {
    place = "-" + juce::String(count);
  } else {
    const engine::MeterMap meters(session_.song().meters);
    const auto at = static_cast<engine::Tick>(transport_.position());
    const auto bar = meters.BarAt(at);
    place << bar.number << "."
          << (at - bar.start) / engine::MeterMap::TicksPerBeat(meters.At(at)) + 1;
  }
  if (place == std::exchange(place_, place)) return;
  repaint(where_);
}

void Bar::SetTempo(double to, int group) {
  if (to > 0)
    session_.Edit(
        "Change Tempo",
        [bpm = std::clamp(to, engine::TempoMap::kSlowest, engine::TempoMap::kFastest)](auto& song) {
          SetFirst(song.tempo, engine::Tempo{0, bpm});
        },
        group);
  Refresh();
}

juce::PopupMenu Bar::Meters() {
  constexpr std::array<engine::Meter, 8> kMeters{
      {{0, 2, 4}, {0, 3, 4}, {0, 4, 4}, {0, 5, 4}, {0, 6, 8}, {0, 7, 8}, {0, 9, 8}, {0, 12, 8}}};
  juce::PopupMenu menu;
  for (const auto& each : kMeters)
    menu.addItem(TextOf(each), true, TextOf(each) == time_, [this, each] {
      session_.Edit("Change Time Signature", [each](auto& song) { SetFirst(song.meters, each); });
    });
  return menu;
}

void Bar::paint(juce::Graphics& g) {
  const auto& theme = audio::look::ThemeOf(*this);
  audio::DrawText(g, theme, place_,
                  transport_.recording() ? theme.caps[0].brighter(0.5f) : theme.ink, where_,
                  juce::Justification::centred);
  audio::DrawText(g, theme, "BPM", theme.muted, bpm_, juce::Justification::centredLeft);
}

void Bar::resized() {
  auto area = getLocalBounds();
  const auto put = [&](juce::Component& each, int width) {
    each.setBounds(area.removeFromLeft(width * kGrid));
  };
  const auto skip = [&](int width) { area.removeFromLeft(width * kGrid); };
  put(start_, 6);
  put(play_, 7);
  put(record_, 7);
  skip(1);
  where_ = area.removeFromLeft(10 * kGrid);
  skip(1);
  put(loop_, 8);
  put(click_, 13);
  put(count_, 11);
  skip(2);
  put(*tempo_, 7);
  bpm_ = area.removeFromLeft(5 * kGrid);
  put(meter_, 7);
}

}  // namespace studio
