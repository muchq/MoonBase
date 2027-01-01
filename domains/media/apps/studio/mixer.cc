#include "domains/media/apps/studio/mixer.h"

#include <algorithm>
#include <initializer_list>
#include <set>
#include <utility>

#include "domains/media/apps/studio/routes.h"
#include "domains/media/apps/studio/slots.h"
#include "domains/media/apps/studio/target.h"
#include "domains/media/libs/engine/mix.h"
#include "domains/media/libs/project/project.h"

namespace studio {
namespace {

namespace look = audio::look;
using engine::Mix;
using look::kGrid;

constexpr int kEdge = kGrid / 2;  // Of a strip, in its colour.
constexpr int kRow = 2 * kGrid, kGap = kGrid / 2, kOut = 3 * kGrid;
constexpr int kLeastFader = 10 * kGrid, kFaderWidth = 3 * kGrid;
// What a strip has beside its effects, its sends and its fader.
constexpr int kRest = kEdge + kRow + kGap + Mixer::kSlot + kGap + kGap + kOut + kGap + kRow + kGap +
                      kRow + kGap + kRow + kGap;

}  // namespace

struct Mixer::Bus {
  int id;
  std::set<int> after;  // What has its sound, which so can't send to it.
};

class Mixer::Strip final : public juce::Component {
 public:
  Strip(Mixer& all, int track)
      : all_(all),
        session_(all.session_),
        track_(track),
        mix_(session_, track, juce::Slider::LinearVertical, all),
        instrument_(
            "instrument",
            [this] {
              session_.Select(track_);
              return OpenEditor(session_, track_);
            },
            [this](Device& slot) {
              session_.Select(track_);
              all_.show(InstrumentMenu(session_, track_), &slot);
            },
            true),
        add_(
            "add", [] { return false; },
            [this](Device& slot) {
              session_.Select(track_);
              all_.show(EffectsMenu(session_, track_), &slot);
            },
            true),
        out_("out", "Output",
             [this](Choice& from) { all_.show(OutputMenu(session_, track_), &from); }),
        name_(session_, track) {
    setComponentID(track == engine::kMix ? juce::String("strip main")
                                         : "strip " + juce::String(track));
    setInterceptsMouseClicks(false, true);
    setFocusContainerType(FocusContainerType::focusContainer);
    rack_.setComponentID("sends");
    rack_.setInterceptsMouseClicks(false, true);
    rack_.addAndMakeVisible(add_);
    add_.ShowEmpty("+ Effect");
    for (juce::Component* const each : std::initializer_list<juce::Component*>{
             &instrument_, &rack_, &out_, &mix_.pan, &mix_.volume, &mix_.mute, &mix_.solo})
      addAndMakeVisible(*each);
    addChildComponent(name_);
  }

  int track() const { return track_; }
  void Rename() { name_.Open(); }
  // What could play it, if there is anything.
  void Offer() {
    if (!session_.Instruments().isEmpty())
      all_.show(InstrumentsMenu(session_, track_), &instrument_);
  }
  // Whether it is where the name is, from its top left.
  bool OnName(juce::Point<int> at) const { return name_.getBounds().contains(at); }

  // After a change in the song, which has these buses, and this in `row`.
  void Refresh(const std::vector<Bus>& buses, size_t row) {
    const auto* const track = project::Find(session_.song(), track_);
    const Shown shown{track ? track->name : juce::String(kMain), row, track_ == session_.shown(),
                      track == nullptr || session_.heard(track_)};
    if (std::exchange(shown_, shown) != shown) repaint();
    setTitle(shown.name);
    name_.Refresh(shown.name);
    instrument_.setVisible(track != nullptr && !track->bus);
    if (track != nullptr && track->instrument)
      instrument_.Show(track->instrument->name, true, session_.TroubleWith(track_).isNotEmpty());
    else
      instrument_.ShowEmpty("+ Instrument");
    FillEffects();
    out_.setVisible(track != nullptr);
    out_.Show({OutputOf(session_, track_), {}});
    mix_.Refresh();
    Fill(buses, track);
    Read();
  }

  void Tick(float level) {
    mix_.volume.Light(std::min<double>(level, Mix::kLoudest));
    mix_.Follow();
    for (const auto& each : knobs_) each.knob->Follow();
    Read();
  }

  // Has the effects and the sends as far up as this, in as much room.
  void Scroll(int down, int room) {
    down_ = down;
    room_ = room;
    resized();
  }

 private:
  struct Shown {
    juce::String name;
    size_t row = 0;
    bool chosen = false, heard = false;
    bool operator==(const Shown&) const = default;
  };
  struct Effect {
    int id;
    std::unique_ptr<Device> slot;
  };
  struct Each {
    size_t row;
    std::unique_ptr<SendKnob> knob;
  };

  void FillEffects() {
    const auto& effects = *project::EffectsOf(session_.song(), track_);
    if (!std::ranges::equal(effects_, effects, {}, &Effect::id, &project::Effect::id)) {
      effects_.clear();
      for (const auto& effect : effects) {
        const int id = effect.id;
        effects_.push_back({id, std::make_unique<Device>(
                                    "effect " + juce::String(id),
                                    [this, id] {
                                      session_.Select(track_);
                                      return OpenEditor(session_, id);
                                    },
                                    [this, id](Device& slot) {
                                      session_.Select(track_);
                                      all_.show(EffectMenu(session_, id), &slot);
                                    },
                                    true)});
        rack_.addAndMakeVisible(*effects_.back().slot);
      }
    }
    for (size_t i = 0; i < effects.size(); ++i)
      effects_[i].slot->Show(effects[i].plugin.name, effects[i].on,
                             effects[i].on && session_.TroubleWith(effects[i].id).isNotEmpty());
  }

  // With a knob for each of `buses` that it could send to.
  void Fill(const std::vector<Bus>& buses, const project::Track* track) {
    auto last = std::exchange(knobs_, {});
    if (track != nullptr)
      for (size_t row = 0; row < buses.size(); ++row) {
        const int bus = buses[row].id;
        if (bus == track->out || buses[row].after.contains(track_)) continue;
        const auto there = std::ranges::find_if(
            last, [&](const auto& each) { return each.knob && each.knob->bus() == bus; });
        auto knob = there == last.end() ? std::make_unique<SendKnob>(session_, track_, bus, all_)
                                        : std::move(there->knob);
        knob->on_menu = [this, bus] { all_.show(SendMenu(session_, track_, bus), nullptr); };
        rack_.addAndMakeVisible(*knob);
        knob->Refresh();
        knobs_.push_back({row, std::move(knob)});
      }
    PlaceRack();
  }

  void PlaceRack() {
    const int width = rack_.getWidth();
    const auto slot = [&](size_t row) {
      return juce::Rectangle(0, static_cast<int>(row) * kSlot - down_, width, kSlot - kGap);
    };
    for (size_t row = 0; row < effects_.size(); ++row) effects_[row].slot->setBounds(slot(row));
    add_.setBounds(slot(effects_.size()));
    const int sends = all_.slots_ * kSlot - down_;
    for (const auto& each : knobs_)
      each.knob->setBounds(0, sends + static_cast<int>(each.row) * kSend, width, kSend);
  }

  // What the fader is at.
  void Read() {
    const auto text = mix_.volume.getTextFromValue(mix_.volume.getValue());
    if (std::exchange(reading_, text) != text) repaint(read_);
  }

  std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override {
    return std::make_unique<juce::AccessibilityHandler>(*this, juce::AccessibilityRole::group);
  }

  void paint(juce::Graphics& g) override {
    const auto& theme = look::ThemeOf(*this);
    auto area = getLocalBounds().withTrimmedRight(1);
    g.setColour(shown_.chosen ? theme.card : theme.card.darker(0.5f));
    g.fillRect(area);
    g.setColour(track_ == engine::kMix ? theme.muted : ColourOf(theme, shown_.row));
    g.fillRect(area.removeFromTop(kEdge));
    g.setFont(look::Type());
    g.setColour(!shown_.heard   ? theme.muted.withAlpha(0.5f)
                : shown_.chosen ? theme.ink
                                : theme.muted);
    if (!name_.isVisible())
      g.drawText(shown_.name, name_.getBounds(), juce::Justification::centredLeft, true);
    g.drawText(reading_, read_, juce::Justification::centred, false);
  }

  void resized() override {
    auto area = getLocalBounds().withTrimmedRight(1).withTrimmedTop(kEdge).reduced(kGrid, 0);
    name_.setBounds(area.removeFromTop(kRow));
    area.removeFromTop(kGap);
    instrument_.setBounds(area.removeFromTop(kSlot).withTrimmedBottom(kGap));
    rack_.setBounds(area.removeFromTop(room_));
    area.removeFromTop(kGap);
    out_.setBounds(area.removeFromTop(kOut));
    area.removeFromTop(kGap);
    area.removeFromBottom(kGap);
    auto keys = area.removeFromBottom(kRow);
    mix_.mute.setBounds(keys.removeFromLeft(keys.getWidth() / 2 - kGap));
    mix_.solo.setBounds(keys.withTrimmedLeft(2 * kGap));
    area.removeFromBottom(kGap);
    read_ = area.removeFromBottom(kRow);
    mix_.pan.setBounds(area.removeFromTop(kRow));
    area.removeFromTop(kGap);
    mix_.volume.setBounds(area.withSizeKeepingCentre(kFaderWidth, area.getHeight()));
    PlaceRack();
  }

  Mixer& all_;
  Session& session_;
  const int track_;
  Shown shown_;
  juce::String reading_;
  juce::Rectangle<int> read_;
  int down_ = 0, room_ = 0;
  MixControls mix_;
  Device instrument_, add_;
  Choice out_;
  juce::Component rack_;  // With its effects and its sends.
  std::vector<Effect> effects_;
  std::vector<Each> knobs_;
  NameField name_;
};

Mixer::Mixer(Session& session, std::function<float(int)> level)
    : session_(session), level_(std::move(level)) {
  setComponentID("mixer");
  setTitle("Mixer");
  setOpaque(true);
}

Mixer::~Mixer() = default;

void Mixer::Refresh() {
  const auto& song = session_.song();
  auto last = std::exchange(strips_, {});
  if (const int now = session_.songs(); std::exchange(song_, now) != now) last.clear();
  std::vector<Bus> buses;
  for (const auto& track : song.tracks)
    if (track.bus) buses.push_back({track.id, project::ReachedFrom(song, {track.id})});
  buses_ = buses.size();
  size_t most = song.effects.size();
  for (const auto& track : song.tracks)
    if (!track.mover) most = std::max(most, track.effects.size());
  slots_ = static_cast<int>(most) + 1;  // With where one is added.
  const auto add = [&](int id, size_t row) {
    const auto there = std::ranges::find_if(
        last, [&](const auto& strip) { return strip != nullptr && strip->track() == id; });
    auto strip = there == last.end() ? std::make_unique<Strip>(*this, id) : std::move(*there);
    addAndMakeVisible(*strip);
    strip->Refresh(buses, row);
    strips_.push_back(std::move(strip));
  };
  for (size_t i = 0; i < song.tracks.size(); ++i)
    if (!song.tracks[i].mover) add(song.tracks[i].id, i);
  add(engine::kMix, 0);
  strips_.back()->toFront(false);  // The others go behind it.
  Place();
  const int shown = session_.shown();
  if (std::exchange(shown_, shown) != shown) LookAt(shown);
}

void Mixer::Tick() {
  for (const auto& strip : strips_) strip->Tick(level_(strip->track()));
}

int Mixer::Room() const {
  const int most = std::max(0, getHeight() - kTop - kRest - kLeastFader);
  if (most >= Rack()) return Rack();
  // Up to the middle of a row, so that it shows that there are more.
  int room = 0;
  for (int row = 0, top = 0; top < Rack(); ++row) {
    const int height = row < slots_ ? kSlot : kSend;
    if (top + height / 2 <= most) room = top + height / 2;
    top += height;
  }
  return room;
}

int Mixer::Rack() const { return slots_ * kSlot + static_cast<int>(buses_) * kSend; }

void Mixer::Place() {
  if (strips_.empty()) return;
  const int count = static_cast<int>(strips_.size());  // With where one is added for the main one.
  const int room = Room();
  left_ = std::clamp(left_, 0, std::max(0, (count + 1) * kStrip - getWidth()));
  down_ = std::clamp(down_, 0, std::max(0, Rack() - room));
  int x = -left_;
  for (const auto& strip : strips_) {
    const bool main = strip == strips_.back();
    strip->Scroll(down_, room);
    strip->setBounds(main ? getWidth() - kStrip : std::exchange(x, x + kStrip), kTop, kStrip,
                     getHeight() - kTop);
  }
  if (std::exchange(add_, Add()) != add_) repaint();
}

void Mixer::LookAt(int track) {
  for (size_t i = 0; i + 1 < strips_.size(); ++i)
    if (strips_[i]->track() == track) {
      const int at = static_cast<int>(i) * kStrip;
      left_ = std::clamp(left_, std::min(at, at + 2 * kStrip - getWidth()), at);
      Place();
    }
}

Mixer::Strip* Mixer::At(juce::Point<int> at) const {
  // From the last, as that is in front.
  const auto strip = std::find_if(strips_.rbegin(), strips_.rend(),
                                  [&](const auto& each) { return each->getBounds().contains(at); });
  return strip == strips_.rend() ? nullptr : strip->get();
}

juce::Rectangle<int> Mixer::Add() const {
  return {(static_cast<int>(strips_.size()) - 1) * kStrip - left_, kTop + kEdge, kStrip, kRow};
}

void Mixer::Rename(int track) {
  if (project::Find(session_.song(), track) == nullptr) return;
  LookAt(track);
  for (const auto& strip : strips_)
    if (strip->track() == track) strip->Rename();
}

void Mixer::mouseDown(const juce::MouseEvent& event) {
  const auto at = event.getPosition();
  const auto* const strip = At(at);
  const int track = strip ? strip->track() : 0;
  if (strip) session_.Select(track);
  if (event.mods.isPopupMenu())
    show(TrackMenu(session_, track, [this, track] { Rename(track); }), nullptr);
  else if (!strip && Add().contains(at)) {
    session_.AddTrack();
    for (const auto& each : strips_)
      if (each->track() == session_.track()) each->Offer();
  }
}

void Mixer::mouseDoubleClick(const juce::MouseEvent& event) {
  const auto at = event.getPosition();
  auto* const strip = At(at);
  if (!event.mods.isPopupMenu() && strip && strip->OnName(at - strip->getPosition()))
    Rename(strip->track());
}

void Mixer::mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel) {
  constexpr float kPixels = 256.0f;  // To one of the wheel's.
  const auto moved = [&](float by) { return juce::roundToInt(by * kPixels); };
  const int rack = kTop + kEdge + kRow + kGap + kSlot;
  const bool over = juce::Range(rack, rack + Room()).contains(event.y);
  const bool along = std::abs(wheel.deltaX) > std::abs(wheel.deltaY);
  if (!along && over && Room() < Rack())
    down_ -= moved(wheel.deltaY);
  else
    left_ -= moved(along ? wheel.deltaX : wheel.deltaY);
  Place();
}

void Mixer::paint(juce::Graphics& g) {
  const auto& theme = look::ThemeOf(*this);
  g.fillAll(theme.well);
  g.setFont(look::Type());
  g.setColour(theme.muted);
  g.drawText("+ Add Track", Add().reduced(kGrid, 0), juce::Justification::centredLeft, true);
}

void Mixer::resized() { Place(); }

}  // namespace studio
