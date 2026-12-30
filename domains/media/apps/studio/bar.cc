#include "domains/media/apps/studio/bar.h"

#include <algorithm>
#include <array>
#include <functional>
#include <initializer_list>
#include <utility>

namespace studio {
namespace {

using audio::look::kGrid;
using engine::kTicksPerBeat;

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

// `text` may change later.
audio::Sketch Showing(const juce::String& text) {
  return [&text](juce::Graphics& g, juce::Rectangle<int> area) {
    g.setFont(audio::look::Type());
    g.drawText(text, area, juce::Justification::centred, false);
  };
}

juce::String TextOf(const engine::Meter& meter) {
  return juce::String(meter.beats) + "/" + juce::String(meter.unit);
}

// Puts `value` where the song begins, instead of what is there.
template <typename Each>
void SetFirst(std::vector<Each>& all, Each value) {
  const auto first = std::ranges::min_element(all, {}, &Each::at);
  if (first == all.end()) return all.push_back(value);
  value.at = first->at;
  *first = value;
}

}  // namespace

Bar::Bar(Session& session, Transport& transport)
    : session_(session),
      transport_(transport),
      start_("to start", "Back to the start", Filled(ToTheStart), [this] { transport_.GoTo(0); }),
      play_("play", "Play", Filled(Triangle), [this] { transport_.Toggle(); }),
      record_("record", "Record", Filled(Circle), [this] { transport_.Record(); }),
      loop_("loop", "Loop", audio::Words("Loop"),
            [this] { transport_.SetLooping(!transport_.looping()); }),
      click_("metronome", "Metronome", audio::Words("Metronome"),
             [this] { session_.SetMetronome(!session_.metronome()); }),
      count_("count in", "Count in", audio::Words("Count in"),
             [this] { transport_.SetCountsIn(!transport_.counts_in()); }),
      meter_("meter", "Time signature", Showing(time_), [this] {
        Meters().showMenuAsync(juce::PopupMenu::Options().withTargetComponent(meter_));
      }) {
  setComponentID("bar");
  tempo_.setComponentID("tempo");
  tempo_.setTitle("Tempo");
  tempo_.setEditable(true);
  tempo_.setFont(audio::look::Type());
  tempo_.setJustificationType(juce::Justification::centredRight);
  tempo_.onTextChange = [this] { SetTempo(); };
  for (juce::Component* const each : std::initializer_list<juce::Component*>{
           &start_, &play_, &record_, &loop_, &click_, &count_, &tempo_, &meter_})
    addAndMakeVisible(*each);
  Refresh();
}

engine::Meter Bar::meter() const {
  const auto& meters = session_.song().meters;
  return meters.empty() ? engine::Meter{}
                        : *std::ranges::min_element(meters, {}, &engine::Meter::at);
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
  time_ = TextOf(meter());
  tempo_.setText(juce::String(engine::TempoMap(session_.song().tempo).stretches()[0].bpm),
                 juce::dontSendNotification);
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

void Bar::SetTempo() {
  const double typed = tempo_.getText().getDoubleValue();
  if (typed > 0)
    session_.Edit("changing the tempo",
                  [bpm = std::clamp(typed, engine::TempoMap::kSlowest, engine::TempoMap::kFastest)](
                      auto& song) { SetFirst(song.tempo, engine::Tempo{0, bpm}); });
  Refresh();
}

juce::PopupMenu Bar::Meters() {
  constexpr std::array<engine::Meter, 8> kMeters{
      {{0, 2, 4}, {0, 3, 4}, {0, 4, 4}, {0, 5, 4}, {0, 6, 8}, {0, 7, 8}, {0, 9, 8}, {0, 12, 8}}};
  juce::PopupMenu menu;
  for (const auto& each : kMeters)
    menu.addItem(TextOf(each), true, TextOf(each) == time_, [this, each] {
      session_.Edit("changing the time signature",
                    [each](auto& song) { SetFirst(song.meters, each); });
    });
  return menu;
}

void Bar::paint(juce::Graphics& g) {
  const auto& theme = audio::look::ThemeOf(*this);
  audio::DrawText(g, theme, place_,
                  transport_.recording() ? theme.caps[0].brighter(0.5f) : theme.ink, where_,
                  juce::Justification::centred);
  audio::DrawText(g, theme, "bpm", theme.muted, bpm_, juce::Justification::centredLeft);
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
  put(tempo_, 7);
  bpm_ = area.removeFromLeft(5 * kGrid);
  put(meter_, 7);
}

}  // namespace studio
