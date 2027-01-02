#include "domains/media/apps/studio/mixer.h"

#include <algorithm>
#include <initializer_list>
#include <set>
#include <utility>

#include "domains/media/apps/studio/appearance.h"
#include "domains/media/apps/studio/routes.h"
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
constexpr int kLeastFader = 9 * kGrid, kFaderWidth = 3 * kGrid;
// What a strip has beside its effects, its sends and its fader.
constexpr int kRest = kEdge + kRow + kGap + Mixer::kSlot + kGap + kGap + kOut + kGap + kRow + kGap +
                      kRow + kGap + kRow + kGap;
static_assert(Mixer::kLeast ==
              Mixer::kDivider + kRest + kLeastFader + 3 * Mixer::kSlot / 2 + 3 * Mixer::kSend / 2);

// Without its unit, as there is no room.
juce::String Short(double decibels) {
  return VolumeText(decibels).upToLastOccurrenceOf(" ", false, false);
}

// The loudest that a track has been since they were all last reset.
class Peak final : public LeftOnly<juce::Button> {
 public:
  explicit Peak(std::function<void()> forget) : LeftOnly("Peak") {
    setComponentID("peak");
    setWantsKeyboardFocus(false);
    setTooltip("Peak. Click to reset all.");
    onClick = std::move(forget);
    Show(Meter::kQuietest);
  }
  void Show(float top) {
    const auto text = Short(top);
    // By what it says, so that +0.0 and its colour agree.
    over_ = text.startsWith("+");
    if (std::exchange(text_, text) == text) return;
    setTitle("Peak: " + VolumeText(top));
    repaint();
  }

 private:
  void paintButton(juce::Graphics& g, bool, bool) override {
    const auto& theme = look::ThemeOf(*this);
    g.setFont(look::Type(look::kSmall));
    g.setColour(over_ ? Warning(theme) : theme.muted);
    g.drawText(text_, getLocalBounds(), juce::Justification::centred, false);
  }

  juce::String text_;
  bool over_ = false;  // Over full scale, where the main track clips.
};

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
              all_.Choose(track_);
              return OpenEditor(session_, track_);
            },
            [this](Device& slot) {
              all_.Choose(track_);
              all_.show(InstrumentMenu(session_, track_), &slot);
            }),
        add_(
            "add", [] { return false; },
            [this](Device& slot) {
              all_.Choose(track_);
              all_.show(EffectsMenu(session_, track_), &slot);
            }),
        out_("out", "Output",
             [this](Choice& from) { all_.show(OutputMenu(session_, track_), &from); }),
        peak_([this] { all_.on_forget(); }),
        name_(session_, track) {
    setComponentID(track == engine::kMix ? juce::String("strip main")
                                         : "strip " + juce::String(track));
    setInterceptsMouseClicks(false, true);
    setFocusContainerType(FocusContainerType::focusContainer);
    fx_.setComponentID("effects");
    sends_.setComponentID("sends");
    for (auto* const each : {&fx_, &sends_}) each->setInterceptsMouseClicks(false, true);
    fx_.addAndMakeVisible(add_);
    add_.ShowEmpty("+ Effect");
    for (juce::Component* const each :
         std::initializer_list<juce::Component*>{&instrument_, &fx_, &sends_, &out_, &mix_.pan,
                                                 &mix_.volume, &peak_, &mix_.mute, &mix_.solo})
      addAndMakeVisible(*each);
    addChildComponent(name_);
  }

  int track() const { return track_; }
  void Rename() { name_.Open(); }
  // What could play it.
  void Offer() { all_.show(InstrumentsMenu(session_, track_), &instrument_); }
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
    ShowInstrument(instrument_, session_, track_);
    FillEffects();
    out_.setVisible(track != nullptr);
    out_.Show({OutputOf(session_, track_), {}});
    mix_.Refresh();
    Fill(buses, track);
    Read();
  }

  void Tick(const Meter& meter) {
    mix_.volume.Light(std::min<double>(meter.decibels(), Mix::kLoudest));
    peak_.Show(meter.top());
    mix_.Follow();
    for (const auto& each : knobs_) each.knob->Follow();
    Read();
  }

  // After a change in its size, or in how much of it scrolls.
  void Arrange() {
    auto area = getLocalBounds().withTrimmedRight(1).withTrimmedTop(kEdge).reduced(kGrid, 0);
    name_.setBounds(area.removeFromTop(kRow));
    area.removeFromTop(kGap);
    instrument_.setBounds(area.removeFromTop(kSlot).withTrimmedBottom(kGap));
    fx_.setBounds(area.removeFromTop(all_.fx_.room));
    sends_.setBounds(area.removeFromTop(all_.sends_.room));
    area.removeFromTop(kGap);
    out_.setBounds(area.removeFromTop(kOut));
    area.removeFromTop(kGap);
    area.removeFromBottom(kGap);
    auto keys = area.removeFromBottom(kRow);
    mix_.mute.setBounds(keys.removeFromLeft(keys.getWidth() / 2 - kGap));
    mix_.solo.setBounds(keys.withTrimmedLeft(2 * kGap));
    area.removeFromBottom(kGap);
    read_ = area.removeFromBottom(kRow);
    peak_.setBounds(read_.removeFromRight(read_.getWidth() / 2));
    mix_.pan.setBounds(area.removeFromTop(kRow));
    area.removeFromTop(kGap);
    mix_.volume.setBounds(area.withSizeKeepingCentre(kFaderWidth, area.getHeight()));
    PlacePanes();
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
                                      all_.Choose(track_);
                                      return OpenEditor(session_, id);
                                    },
                                    [this, id](Device& slot) {
                                      all_.Choose(track_);
                                      all_.show(EffectMenu(session_, id), &slot);
                                    })});
        fx_.addAndMakeVisible(*effects_.back().slot);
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
        sends_.addAndMakeVisible(*knob);
        knob->Refresh();
        knobs_.push_back({row, std::move(knob)});
      }
    PlacePanes();
  }

  void PlacePanes() {
    const auto slot = [&](size_t row) {
      return juce::Rectangle(0, static_cast<int>(row) * kSlot - all_.fx_.down, fx_.getWidth(),
                             kSlot - kGap);
    };
    for (size_t row = 0; row < effects_.size(); ++row) effects_[row].slot->setBounds(slot(row));
    add_.setBounds(slot(effects_.size()));
    for (const auto& each : knobs_)
      each.knob->setBounds(0, static_cast<int>(each.row) * kSend - all_.sends_.down,
                           sends_.getWidth(), kSend);
  }

  // What the fader is at.
  void Read() {
    const auto text = Short(mix_.volume.getValue());
    if (std::exchange(reading_, text) != text) repaint(read_);
  }

  std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override {
    return std::make_unique<juce::AccessibilityHandler>(*this, juce::AccessibilityRole::group);
  }

  void paint(juce::Graphics& g) override {
    const auto& theme = look::ThemeOf(*this);
    auto area = getLocalBounds().withTrimmedRight(1);
    g.setColour(shown_.chosen ? theme.card : theme.panel);
    g.fillRect(area);
    g.setColour(track_ == engine::kMix ? theme.muted : ColourOf(theme, shown_.row));
    g.fillRect(area.removeFromTop(kEdge));
    g.setFont(look::Type(look::kSmall));
    g.setColour(!shown_.heard   ? theme.muted.withAlpha(0.5f)
                : shown_.chosen ? theme.ink
                                : theme.muted);
    if (!name_.isVisible())
      g.drawText(shown_.name, name_.getBounds(), juce::Justification::centredLeft, true);
    g.drawText(reading_, read_, juce::Justification::centred, false);
    g.setColour(theme.muted);
    const auto fader = mix_.volume.getBounds();
    for (const auto& [mark, at] : mix_.volume.Marks()) {
      const int y = fader.getY() + at;
      g.fillRect(fader.getX() - 1, y, 4, 1);
      g.drawText((mark > 0 ? "+" : "") + juce::String(std::abs(mark)), 0, y - kGrid,
                 fader.getX() - kGap, 2 * kGrid, juce::Justification::centredRight, false);
    }
  }

  void resized() override { Arrange(); }

  Mixer& all_;
  Session& session_;
  const int track_;
  Shown shown_;
  juce::String reading_;
  juce::Rectangle<int> read_;
  MixControls mix_;
  Device instrument_, add_;
  Choice out_;
  Peak peak_;
  juce::Component fx_, sends_;
  std::vector<Effect> effects_;
  std::vector<Each> knobs_;
  NameField name_;
};

Mixer::Mixer(Session& session, std::function<Meter(int)> meter)
    : session_(session), meter_(std::move(meter)) {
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
  sends_.all = static_cast<int>(buses.size()) * kSend;
  size_t most = song.effects.size();
  for (const auto& track : song.tracks)
    if (!track.mover) most = std::max(most, track.effects.size());
  fx_.all = (static_cast<int>(most) + 1) * kSlot;  // With where one is added.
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
  for (const auto& strip : strips_) strip->Tick(meter_(strip->track()));
}

void Mixer::FitPanes() {
  const int most = std::max(0, getHeight() - top_ - kRest - kLeastFader);
  const auto fit = [](Pane& pane, int room, int row) {
    // Up to the middle of a row, so that it shows that there are more.
    pane.room = room >= pane.all ? pane.all : std::max(0, (room - row / 2) / row * row + row / 2);
    pane.Scroll(0);
  };
  // However many effects there are, a few sends stay in sight.
  const int sends = std::max(most - fx_.all, std::clamp(most / 2, 3 * kSend / 2, 5 * kSend / 2));
  fit(sends_, sends, kSend);
  fit(fx_, most - sends_.room, kSlot);
}

void Mixer::Place() {
  if (strips_.empty()) return;
  const int count = static_cast<int>(strips_.size());  // With where one is added for the main one.
  FitPanes();
  left_ = std::clamp(left_, 0, std::max(0, (count + 1) * kStrip - getWidth()));
  int x = -left_;
  for (const auto& strip : strips_) {
    const bool main = strip == strips_.back();
    strip->setBounds(main ? getWidth() - kStrip : std::exchange(x, x + kStrip), top_, kStrip,
                     getHeight() - top_);
    strip->Arrange();
  }
  if (std::exchange(add_, Add()) != add_) repaint();
}

void Mixer::Choose(int track) {
  on_choose();
  session_.Select(track);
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
  return {(static_cast<int>(strips_.size()) - 1) * kStrip - left_, top_ + kEdge, kStrip, kRow};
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
  if (strip) Choose(track);
  if (event.mods.isPopupMenu())
    show(TrackMenu(session_, track, [this, track] { Rename(track); }), nullptr);
  else if (!strip && Add().contains(at)) {
    on_choose();
    if (!AddTrackToAsk(session_)) return;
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
  int top = top_ + kEdge + kRow + kGap + kSlot;
  Pane* over = nullptr;
  for (auto* const pane : {&fx_, &sends_}) {
    if (juce::Range(top, top + pane->room).contains(event.y) && pane->room < pane->all) over = pane;
    top += pane->room;
  }
  const bool along = std::abs(wheel.deltaX) > std::abs(wheel.deltaY);
  if (!along && over)
    over->Scroll(-moved(wheel.deltaY));
  else
    left_ -= moved(along ? wheel.deltaX : wheel.deltaY);
  Place();
}

void Mixer::paint(juce::Graphics& g) {
  const auto& theme = look::ThemeOf(*this);
  g.fillAll(theme.well);
  g.setFont(look::Type(look::kSmall));
  g.setColour(theme.muted);
  g.drawText("+ Add Track", Add().reduced(kGrid, 0), juce::Justification::centredLeft, true);
}

void Mixer::resized() { Place(); }

}  // namespace studio
