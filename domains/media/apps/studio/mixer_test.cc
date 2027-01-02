#include "domains/media/apps/studio/mixer.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

#include "domains/media/apps/studio/controls.h"
#include "domains/media/apps/studio/meter.h"
#include "domains/media/apps/studio/slots.h"
#include "domains/media/libs/audio/testing/contrast.h"
#include "domains/media/libs/audio/testing/repaints.h"

namespace studio {
namespace {

using audio::look::kGrid;
using testing::ElementsAre;

constexpr int kRight = juce::ModifierKeys::rightButtonModifier;

class MixerTest : public ::testing::Test {
 protected:
  MixerTest() {
    mixer.setLookAndFeel(&look);
    session.on_change = [this] { mixer.Refresh(); };
    mixer.show = [this](const juce::PopupMenu& menu, juce::Component* from) {
      shown.push_back(menu.getNumItems());
      last = menu;
      beside = from;
    };
    mixer.setSize(10 * Mixer::kStrip, 43 * kGrid);
    session.Edit("a song", [](auto& song) {
      song.tracks = {{.name = "Kick", .instrument = {}, .id = 1},
                     {.name = "Bass", .instrument = {}, .id = 2},
                     {.name = "Drums", .instrument = {}, .id = 3, .bus = true},
                     {.name = "Echo", .instrument = {}, .id = 4, .bus = true}};
    });
    session.Select(1);
  }
  ~MixerTest() override {
    session.on_change = [] {};
    mixer.setLookAndFeel(nullptr);
  }

  static juce::Component* Find(juce::Component& in, const juce::String& id) {
    for (auto* const each : in.getChildren()) {
      if (each->getComponentID() == id) return each;
      if (auto* const inside = Find(*each, id)) return inside;
    }
    return nullptr;
  }
  juce::Component& StripOf(int track) {
    auto* const strip = mixer.findChildWithID(
        track == engine::kMix ? juce::String("strip main") : "strip " + juce::String(track));
    if (strip == nullptr) throw std::runtime_error("no strip");
    return *strip;
  }
  template <typename Part = juce::Slider>
  Part& Of(int track, const juce::String& id) {
    auto* const part = dynamic_cast<Part*>(Find(StripOf(track), id));
    if (part == nullptr) throw std::runtime_error(id.toStdString());
    return *part;
  }
  bool Has(int track, const juce::String& id) {
    const auto* const part = Find(StripOf(track), id);
    return part != nullptr && part->isVisible();
  }
  std::vector<std::string> Strips() const {
    std::vector<std::pair<int, std::string>> there;
    for (const auto* const each : mixer.getChildren())
      there.emplace_back(each->getX(), each->getTitle().toStdString());
    std::ranges::sort(there);
    std::vector<std::string> names;
    for (const auto& each : there) names.push_back(each.second);
    return names;
  }

  static juce::MouseEvent Event(juce::Component& on, juce::Point<int> at, juce::Point<int> from,
                                int clicks = 1,
                                int button = juce::ModifierKeys::leftButtonModifier) {
    const auto now = juce::Time::getCurrentTime();
    return {juce::Desktop::getInstance().getMainMouseSource(),
            at.toFloat(),
            juce::ModifierKeys(button),
            0.0f,
            0.0f,
            0.0f,
            0.0f,
            0.0f,
            &on,
            &on,
            now,
            from.toFloat(),
            now,
            clicks,
            at != from};
  }
  static void Press(juce::Component& on, juce::Point<int> by, bool lets_go = true) {
    const auto from = on.getLocalBounds().getCentre();
    on.mouseDown(Event(on, from, from));
    on.mouseDrag(Event(on, from + by, from));
    if (lets_go) on.mouseUp(Event(on, from + by, from));
  }
  void ClickOn(int track, int button = juce::ModifierKeys::leftButtonModifier, int clicks = 1) {
    const auto at = StripOf(track).getBounds().getTopLeft() + juce::Point(3 * kGrid, kGrid);
    const auto event = Event(mixer, at, at, clicks, button);
    clicks == 1 ? mixer.mouseDown(event) : mixer.mouseDoubleClick(event);
  }
  static juce::PluginDescription Plugin(const char* name, bool instrument) {
    juce::PluginDescription plugin;
    plugin.pluginFormatName = "VST3";
    plugin.name = name;
    plugin.fileOrIdentifier = juce::String("/") + name;
    plugin.uniqueId = plugin.name.hashCode();
    plugin.isInstrument = instrument;
    plugin.numInputChannels = plugin.numOutputChannels = 2;
    return plugin;
  }
  static void Click(juce::Button& on, int button = juce::ModifierKeys::leftButtonModifier) {
    dynamic_cast<Device&>(on).clicked(juce::ModifierKeys(button));
  }
  void Pick(const juce::String& text) {
    for (juce::PopupMenu::MenuItemIterator each(last, true); each.next();)
      if (each.getItem().text == text) return each.getItem().action();
    FAIL() << text;
  }
  // What is in the slots of a strip, from the top.
  std::vector<std::string> Slots(int track) {
    std::vector<std::pair<int, std::string>> there;
    const std::function<void(juce::Component&)> look_in = [&](juce::Component& in) {
      for (auto* const each : in.getChildren()) {
        if (dynamic_cast<Device*>(each) && each->isVisible())
          there.emplace_back(mixer.getLocalPoint(each, juce::Point<int>()).y,
                             each->getTitle().toStdString());
        look_in(*each);
      }
    };
    look_in(StripOf(track));
    std::ranges::sort(there);
    std::vector<std::string> names;
    for (const auto& each : there) names.push_back(each.second);
    return names;
  }
  void Wheel(juce::Point<int> at, float x, float y) {
    mixer.mouseWheelMove(
        Event(mixer, at, at),
        {.deltaX = x, .deltaY = y, .isReversed = false, .isSmooth = true, .isInertial = false});
  }
  const project::Track& Track(int id) const { return *project::Find(session.song(), id); }

  const juce::ScopedJuceInitialiser_GUI juce_;
  Session session{juce::File("/nonexistent/engine"),
                  juce::File(::testing::TempDir()).getChildFile("Untitled.mqstudio")};
  audio::look::LookAndFeel look{audio::look::kSlate};
  std::map<int, float> levels;
  std::vector<int> shown;
  juce::PopupMenu last;
  juce::Component* beside = nullptr;
  Mixer mixer{session, [this](int track) {
                Meter meter;
                if (levels.contains(track))
                  static_cast<void>(meter.Take(juce::Decibels::decibelsToGain(levels[track])));
                return meter;
              }};
};

TEST_F(MixerTest, HasAStripForEachTrackThatIsHeard) {
  EXPECT_THAT(Strips(), ElementsAre("Kick", "Bass", "Drums", "Echo", "Main"));
  EXPECT_EQ(StripOf(1).getX(), 0);
  EXPECT_EQ(StripOf(4).getX(), 3 * Mixer::kStrip);
  EXPECT_EQ(StripOf(engine::kMix).getRight(), mixer.getWidth());
  session.Select(2);
  session.SetMover(true);
  EXPECT_THAT(Strips(), ElementsAre("Kick", "Drums", "Echo", "Main"));
  session.Undo();
  session.DeleteTrack();
  EXPECT_THAT(Strips(), ElementsAre("Kick", "Drums", "Echo", "Main"));
  auto& name = Of<juce::Label>(1, "name");
  mixer.Rename(1);
  ASSERT_TRUE(name.isBeingEdited());
  session.New();  // Whose first track has the same ID.
  EXPECT_EQ(Strips().back(), "Main");
  ASSERT_EQ(session.song().tracks[0].id, 1);
  EXPECT_FALSE(Of<juce::Label>(1, "name").isBeingEdited());
}

TEST_F(MixerTest, AClickChoosesATrackOrAddsOne) {
  ClickOn(2);
  EXPECT_EQ(session.shown(), 2);
  ClickOn(engine::kMix);
  EXPECT_EQ(session.shown(), engine::kMix);
  EXPECT_EQ(session.undoes(), "a song");
  const juce::Point below{4 * Mixer::kStrip + 20, 200};  // Where nothing says so.
  mixer.mouseDown(Event(mixer, below, below));
  EXPECT_EQ(session.song().tracks.size(), 4u);
  const juce::Point after{4 * Mixer::kStrip + 20, Mixer::kTop + kGrid};
  mixer.mouseDown(Event(mixer, after, after));
  EXPECT_EQ(session.song().tracks.size(), 5u);
  const juce::Point past{6 * Mixer::kStrip + 20, Mixer::kTop + kGrid};
  mixer.mouseDown(Event(mixer, past, past));
  EXPECT_EQ(session.song().tracks.size(), 5u);
}

// Or the keys would play another track while one is mixed.
TEST_F(MixerTest, MixingATrackDoesNotChooseIt) {
  Press(Of(2, "volume"), {0, 20});
  Press(Of(2, "send 4"), {0, -60});
  Of<juce::Button>(2, "mute").onClick();
  EXPECT_LT(Track(2).mix.volume, 0.0);
  EXPECT_TRUE(Track(2).mix.mute);
  EXPECT_EQ(Track(2).sends.size(), 1u);
  EXPECT_EQ(session.track(), 1);
}

TEST_F(MixerTest, AFaderIsUprightAndTheMainOneHasOneToo) {
  for (const int track : {1, engine::kMix}) {
    auto& fader = Of(track, "volume");
    EXPECT_GT(fader.getHeight(), 9 * kGrid);
    Press(fader, {0, 30});
    EXPECT_LT(project::MixOf(session.song(), track)->volume, -1.0);
    Press(fader, {0, -30});
    EXPECT_NEAR(project::MixOf(session.song(), track)->volume, 0.0, 0.5);
  }
  EXPECT_FALSE(Has(engine::kMix, "mute") || Has(engine::kMix, "solo") || Has(engine::kMix, "out") ||
               Has(engine::kMix, "send 3"));
  EXPECT_TRUE(Has(1, "mute") && Has(1, "solo") && Has(1, "out") && Has(1, "pan"));
}

TEST_F(MixerTest, AKnobSendsToABus) {
  auto& knob = Of(1, "send 4");
  EXPECT_EQ(knob.getTitle(), "Send to Echo");
  EXPECT_EQ(knob.getTextFromValue(knob.getValue()), "-inf dB");
  Press(knob, {0, -100}, false);
  EXPECT_TRUE(Track(1).sends.empty());  // It is only heard, until the mouse is up.
  const double level = knob.getValue();
  EXPECT_GT(level, -40.0);
  const auto at = knob.getLocalBounds().getCentre();
  knob.mouseUp(Event(knob, at + juce::Point(0, -100), at));
  ASSERT_EQ(Track(1).sends.size(), 1u);
  EXPECT_EQ(Track(1).sends[0].to, 4);
  EXPECT_EQ(Track(1).sends[0].level, level);
  EXPECT_EQ(session.undoes(), "Change Send");
  EXPECT_EQ(Of(1, "send 3").getValue(), engine::Mix::kQuietest);
  Press(knob, {0, 400});  // All the way down, it sends nothing.
  EXPECT_TRUE(Track(1).sends.empty());
  session.Undo();
  EXPECT_EQ(knob.getValue(), level);
  session.Undo();
  EXPECT_TRUE(Track(1).sends.empty());
  EXPECT_EQ(knob.getValue(), engine::Mix::kQuietest);
}

// On a Mac that makes it a click with the right button, which would leave the drag going.
TEST_F(MixerTest, ADragEndsWhateverKeyIsHeldByThen) {
  auto& knob = Of(1, "send 4");
  auto& fader = Of(1, "volume");
  for (auto* const each : {&knob, &fader}) {
    Press(*each, {0, each == &knob ? -60 : 60}, false);
    const auto at = each->getLocalBounds().getCentre();
    each->mouseUp(Event(*each, at, at, 1, kRight));
  }
  EXPECT_EQ(Track(1).sends.size(), 1u);
  EXPECT_LT(Track(1).mix.volume, 0.0);
}

TEST_F(MixerTest, AKnobSaysHowMuchItSends) {
  auto& knob = dynamic_cast<juce::SettableTooltipClient&>(Of(1, "send 4"));
  EXPECT_EQ(knob.getTooltip(), "Send to Echo: -inf dB");
  session.SetSend(1, 4, -6.0);
  EXPECT_EQ(knob.getTooltip(), "Send to Echo: -6.0 dB");
  session.Edit("a curve", [](auto& song) { song.tracks[0].sends[0].curve = {{0, -20.0f}}; });
  EXPECT_EQ(knob.getTooltip(), "Send to Echo: automated");
}

// Whatever goes round, by a sidechain too.
TEST_F(MixerTest, HasAKnobForEachBusThatTheSongAllows) {
  session.Edit("more", [](auto& song) {
    song.tracks.push_back({.name = "Hall", .instrument = {}, .id = 5, .bus = true});
    song.tracks[2].sends = {{4, 0.0}};
    song.tracks[4].effects = {{.id = 9, .plugin = {}, .hears = 4}};
  });
  int knobs = 0;
  for (const auto& track : session.song().tracks) {
    const auto could = session.BusesFor(track.id);
    for (const int bus : {3, 4, 5}) {
      const bool can = std::ranges::count(could, bus) > 0;
      EXPECT_EQ(Has(track.id, "send " + juce::String(bus)), can) << track.id << " " << bus;
      knobs += can;
    }
  }
  EXPECT_EQ(knobs, 9);  // All three of two tracks, and one way between each pair of buses.
}

TEST_F(MixerTest, ADoubleClickOnAKnobSendsNothing) {
  session.SetSend(1, 4, -6.0);
  auto& knob = Of(1, "send 4");
  const auto at = knob.getLocalBounds().getCentre();
  const auto twice = Event(knob, at, at, 2);
  knob.mouseDown(twice);
  knob.mouseDoubleClick(twice);
  knob.mouseUp(twice);
  EXPECT_TRUE(Track(1).sends.empty());
}

TEST_F(MixerTest, AKnobIsOnlyForWhereItsTrackCouldSend) {
  EXPECT_TRUE(Has(1, "send 3") && Has(1, "send 4"));
  EXPECT_TRUE(Has(3, "send 4"));
  EXPECT_FALSE(Has(3, "send 3"));  // Itself.
  session.SetOut(1, 3);            // All of it goes there.
  EXPECT_FALSE(Has(1, "send 3"));
  EXPECT_TRUE(Has(1, "send 4"));
  session.SetSend(3, 4, 0.0);
  EXPECT_FALSE(Has(4, "send 3"));  // Which would come back to it.
  session.Edit("naming", [](auto& song) { song.tracks[3].name = "Hall"; });
  EXPECT_EQ(Of(2, "send 4").getTitle(), "Send to Hall");
}

TEST_F(MixerTest, ABusIsInTheSameRowOnEveryStrip) {
  session.SetOut(1, 3);
  const auto top = [&](int track, const char* id) {
    return mixer.getLocalPoint(&Of(track, id), juce::Point<int>()).y;
  };
  EXPECT_EQ(top(1, "send 4"), top(2, "send 4"));
  EXPECT_EQ(top(3, "send 4"), top(2, "send 4"));
  EXPECT_LT(top(2, "send 3"), top(2, "send 4"));
}

TEST_F(MixerTest, AKnobFollowsItsCurveAndCannotBeTurned) {
  session.SetSend(1, 4, -6.0);
  session.Edit("a curve", [](auto& song) { song.tracks[0].sends[0].curve = {{0, -20.0f}}; });
  auto& knob = Of(1, "send 4");
  EXPECT_FALSE(knob.isEnabled());
  EXPECT_NEAR(knob.getValue(), -20.0, 0.1);
  const auto before = session.song();
  Press(knob, {0, -50});
  EXPECT_EQ(session.song(), before);
}

// As its knob can't be turned down.
TEST_F(MixerTest, ARightClickOnAKnobRemovesWhatItSends) {
  session.SetSend(1, 4, -6.0);
  session.Edit("a curve", [](auto& song) { song.tracks[0].sends[0].curve = {{0, -20.0f}}; });
  auto& knob = Of(1, "send 4");
  juce::PopupMenu opened;
  mixer.show = [&](const juce::PopupMenu& menu, juce::Component*) { opened = menu; };
  const auto at = knob.getLocalBounds().getCentre();
  knob.mouseDown(Event(knob, at, at, 1, kRight));
  const auto remove = [&](bool can) {
    for (juce::PopupMenu::MenuItemIterator each(opened); each.next();)
      if (each.getItem().text == "Remove Send") {
        EXPECT_EQ(each.getItem().isEnabled, can);
        return can ? each.getItem().action() : void();
      }
    ADD_FAILURE() << "no Remove Send";
  };
  remove(true);
  EXPECT_TRUE(Track(1).sends.empty());
  EXPECT_EQ(session.track(), 1);
  knob.mouseDown(Event(knob, at, at, 1, kRight));
  remove(false);
}

TEST_F(MixerTest, AStripHasASlotForEachPluginAndOneToAddAnother) {
  session.SetInstalled({Plugin("Moono", true), Plugin("Toasty", false), Plugin("Belfry", false)});
  EXPECT_THAT(Slots(1), ElementsAre("+ Instrument", "+ Effect"));
  EXPECT_THAT(Slots(3), ElementsAre("+ Effect"));  // A bus.
  EXPECT_THAT(Slots(engine::kMix), ElementsAre("+ Effect"));
  auto& slot = Of<juce::Button>(2, "instrument");
  Click(slot);
  EXPECT_EQ(beside, &slot);
  EXPECT_EQ(session.shown(), 2);
  Pick("Moono");
  for (const char* const name : {"Toasty", "Belfry"}) {
    Click(Of<juce::Button>(2, "add"));
    Pick(name);
  }
  EXPECT_THAT(Slots(2), ElementsAre("Moono", "Toasty", "Belfry", "+ Effect"));
  session.Select(1);
  Click(slot, kRight);
  EXPECT_EQ(session.shown(), 2);
  EXPECT_THAT(Slots(1), ElementsAre("+ Instrument", "+ Effect"));
  Click(Of<juce::Button>(engine::kMix, "add"));
  session.Select(1);  // While that is open.
  Pick("Toasty");
  EXPECT_THAT(Slots(engine::kMix), ElementsAre("Toasty", "+ Effect"));
}

TEST_F(MixerTest, AnEffectIsMovedBypassedAndRemovedWhereItIs) {
  session.SetInstalled({Plugin("Toasty", false), Plugin("Belfry", false)});
  session.AddEffect(2, Plugin("Toasty", false));
  session.AddEffect(2, Plugin("Belfry", false));
  const auto slot = "effect " + juce::String(Track(2).effects[0].id);
  const auto menu = [&] {
    session.Select(1);
    Click(Of<juce::Button>(2, slot), kRight);
    EXPECT_EQ(session.shown(), 2);
  };
  EXPECT_TRUE(Of<juce::Button>(2, slot).getToggleState());
  menu();
  Pick("Bypass");
  EXPECT_FALSE(Of<juce::Button>(2, slot).getToggleState());
  menu();
  Pick("Move Later");
  EXPECT_THAT(Slots(2), ElementsAre("+ Instrument", "Belfry", "Toasty", "+ Effect"));
  menu();
  Pick("Remove");
  EXPECT_THAT(Slots(2), ElementsAre("+ Instrument", "Belfry", "+ Effect"));
}

// So that each kind of thing is in a row across all of them.
TEST_F(MixerTest, TheSendsAreUnderTheMostEffectsThatAnyHas) {
  mixer.setSize(mixer.getWidth(), 57 * kGrid);
  const auto top = [&](int track, const juce::String& id) {
    return mixer.getLocalPoint(&Of<juce::Component>(track, id), juce::Point<int>()).y;
  };
  for (int i = 0; i < 2; ++i) session.AddEffect(2, Plugin("Toasty", false));
  EXPECT_EQ(top(1, "send 3"), top(2, "send 3"));
  EXPECT_GE(top(2, "send 3"), top(2, "add") + 2 * kGrid);
  EXPECT_LT(top(1, "add"), top(2, "add"));
  EXPECT_EQ(top(1, "out"), top(2, "out"));
  EXPECT_GT(top(1, "out"), top(1, "send 4"));
}

TEST_F(MixerTest, ANewTrackAsksForItsInstrument) {
  session.SetInstalled({Plugin("Moono", true)});
  const juce::Point after{4 * Mixer::kStrip + 20, Mixer::kTop + kGrid};
  mixer.mouseDown(Event(mixer, after, after));
  EXPECT_EQ(beside, &Of<juce::Component>(session.track(), "instrument"));
}

TEST_F(MixerTest, MarksThePluginsThatHaveTrouble) {
  session.SetInstalled({});
  session.Edit("plug-ins", [](auto& song) {
    song.tracks[0].instrument = project::Describe(Plugin("Gone", true));
    song.tracks[0].effects = {{98, project::Describe(Plugin("Lost", false))},
                              {99, project::Describe(Plugin("Off", false)), false}};
  });
  EXPECT_THAT(Slots(1), ElementsAre("Gone, error", "Lost, error", "Off", "+ Effect"));
}

TEST_F(MixerTest, EffectsThatHaveNoRoomScrollAndTheSendsStay) {
  session.Edit("many", [](auto& song) {
    for (int id = 20; id < 32; ++id)
      song.tracks[0].effects.push_back({id, project::Describe(Plugin("Toasty", false))});
  });
  const auto in_sight = [&](const char* id) {
    const auto& slot = Of<juce::Component>(1, id);
    return slot.getParentComponent()->getLocalBounds().contains(slot.getBounds());
  };
  const auto over = [&](const char* id) {
    return mixer.getLocalPoint(&Of<juce::Component>(1, id), juce::Point(5, 5));
  };
  EXPECT_TRUE(in_sight("effect 20") && in_sight("effect 21"));
  EXPECT_FALSE(in_sight("add"));
  EXPECT_TRUE(in_sight("send 3") && in_sight("send 4"));
  EXPECT_GE(over("send 3").y,
            mixer.getLocalPoint(Find(StripOf(1), "effects"), juce::Point<int>()).y +
                Find(StripOf(1), "effects")->getHeight());
  Wheel(over("effect 20"), 0.0f, -100.0f);
  EXPECT_FALSE(in_sight("effect 20"));
  EXPECT_TRUE(in_sight("add"));
  EXPECT_TRUE(in_sight("send 3") && in_sight("send 4"));
  // Of the two, only what the mouse is over moves.
  for (int i = 0; i < 12; ++i) session.AddBus();
  session.Select(1);
  EXPECT_TRUE(in_sight("add"));
  EXPECT_TRUE(in_sight("send 3"));
  Wheel(over("send 3"), 0.0f, -100.0f);
  EXPECT_FALSE(in_sight("send 3"));
  EXPECT_TRUE(in_sight("add"));
  EXPECT_GE(Of(1, "volume").getHeight(), 9 * kGrid);
}

TEST_F(MixerTest, SaysWhereATrackGoes) {
  auto& out = Of<juce::Button>(1, "out");
  EXPECT_EQ(out.getTitle(), "Output: Main");
  out.onClick();
  EXPECT_THAT(shown, ElementsAre(4));  // Main, two buses and a new one.
  EXPECT_EQ(beside, &out);
  session.SetOut(1, 3);
  EXPECT_EQ(out.getTitle(), "Output: Drums");
  EXPECT_EQ(out.getTooltip(), "Output: Drums");  // As there may be no room for all of it.
}

TEST_F(MixerTest, ARightClickOpensTheMenuOfATrack) {
  ClickOn(2, kRight);
  EXPECT_EQ(session.track(), 2);
  auto& fader = Of(1, "volume");
  const juce::Point at{5, 5};
  fader.mouseDown(Event(fader, at, at, 1, kRight));
  EXPECT_EQ(session.track(), 1);
  ClickOn(engine::kMix, kRight);
  EXPECT_EQ(shown.size(), 3u);
  EXPECT_EQ(shown[0], shown[1]);
  EXPECT_EQ(shown[2], 3);
  EXPECT_EQ(beside, nullptr);
}

TEST_F(MixerTest, ADoubleClickOnANameTypesAnother) {
  auto& name = Of<juce::Label>(2, "name");
  ClickOn(2, juce::ModifierKeys::leftButtonModifier, 2);
  ASSERT_NE(name.getCurrentTextEditor(), nullptr);
  name.getCurrentTextEditor()->setText("Sub");
  name.hideEditor(false);
  EXPECT_EQ(Track(2).name, "Sub");
  ClickOn(engine::kMix, juce::ModifierKeys::leftButtonModifier, 2);
  mixer.Rename(99);
  mixer.Rename(engine::kMix);
}

TEST_F(MixerTest, TheChosenTrackComesIntoSight) {
  for (int i = 0; i < 12; ++i) session.AddTrack();
  const int last = session.track();
  const int main = StripOf(engine::kMix).getX();
  EXPECT_EQ(StripOf(last).getRight(), main);
  EXPECT_LT(StripOf(1).getX(), 0);
  session.Select(1);
  EXPECT_EQ(StripOf(1).getX(), 0);
  Wheel({200, 200}, -1.0f, 0.0f);
  const int along = StripOf(1).getX();
  EXPECT_LT(along, 0);
  session.Edit("naming", [](auto& song) { song.tracks[1].name = "Lead"; });
  EXPECT_EQ(StripOf(1).getX(), along);  // Nobody chose another.
  Wheel({200, 200}, 0.0f, 100.0f);
  EXPECT_EQ(StripOf(1).getX(), 0);
  Wheel({200, 200}, 0.0f, -100.0f);
  EXPECT_LE(StripOf(last).getRight(), main);  // And what adds one is beside it.
  EXPECT_EQ(StripOf(engine::kMix).getX(), main);
  mixer.Rename(1);
  EXPECT_EQ(StripOf(1).getX(), 0);
}

TEST_F(MixerTest, TheMainStripIsInFrontOfTheOthers) {
  for (int i = 0; i < 12; ++i) session.AddTrack();
  auto& main = StripOf(engine::kMix);
  EXPECT_EQ(mixer.getIndexOfChildComponent(&main), mixer.getNumChildComponents() - 1);
  session.Select(1);
  const auto at = main.getBounds().getTopLeft() + juce::Point(3 * kGrid, kGrid);
  ASSERT_TRUE(std::ranges::any_of(mixer.getChildren(), [&](const auto* each) {
    return each != &main && each->getBounds().contains(at);
  }));
  ClickOn(engine::kMix);
  EXPECT_EQ(session.shown(), engine::kMix);
}

TEST_F(MixerTest, TheChosenStripIsLit) {
  const auto lit = [&](int track) {
    auto& strip = StripOf(track);
    return strip.createComponentSnapshot({0, kGrid, 1, 1}, false, 1.0f)
        .getPixelAt(0, 0)
        .getBrightness();
  };
  EXPECT_GT(lit(1), lit(2));
  session.Select(2);
  EXPECT_GT(lit(2), lit(1));
}

TEST_F(MixerTest, SaysWhatAFaderIsAtWhileItIsDragged) {
  auto& strip = StripOf(1);
  const auto reading = [&] {
    const auto fader = Of(1, "volume").getBounds();
    const auto image = strip.createComponentSnapshot(
        {0, fader.getBottom(), Mixer::kStrip - 1, 2 * kGrid}, false, 1.0f);
    std::vector<juce::uint32> pixels;
    for (int y = 0; y < image.getHeight(); ++y)
      for (int x = 0; x < image.getWidth(); ++x) pixels.push_back(image.getPixelAt(x, y).getARGB());
    return pixels;
  };
  const auto before = reading();
  Press(Of(1, "volume"), {0, 40}, false);
  mixer.Tick();
  EXPECT_NE(reading(), before);
}

TEST_F(MixerTest, TheWheelMovesTheStripsOverSendsThatAllFit) {
  for (int i = 0; i < 12; ++i) session.AddTrack();
  session.Select(1);
  Wheel(mixer.getLocalPoint(&Of(1, "send 3"), juce::Point(5, 5)), 0.0f, -1.0f);
  EXPECT_LT(StripOf(1).getX(), 0);
}

TEST_F(MixerTest, HasRoomForAllOfItAndScrollsTheSendsThatItHasNot) {
  for (int i = 0; i < 12; ++i) session.AddBus();
  const int last = session.track();
  session.Select(1);
  auto& strip = StripOf(1);
  const auto in_sight = [&](const juce::String& id) {
    const auto& part = Of<juce::Component>(1, id);
    return part.getParentComponent()->getLocalBounds().contains(part.getBounds());
  };
  for (const char* const id :
       {"instrument", "add", "out", "pan", "volume", "mute", "solo", "send 3"})
    EXPECT_TRUE(in_sight(id)) << id;
  EXPECT_GE(Of(1, "volume").getHeight(), 9 * kGrid);
  for (const auto* const each : strip.getChildren())
    for (const auto* const other : strip.getChildren())
      EXPECT_TRUE(each == other || !each->isVisible() || !other->isVisible() ||
                  !each->getBounds().intersects(other->getBounds()))
          << each->getComponentID() << " " << other->getComponentID();
  const auto& sends = *Find(strip, "sends");
  EXPECT_TRUE(std::ranges::any_of(sends.getChildren(), [&](const auto* each) {
    return each->getY() < sends.getHeight() && each->getBottom() > sends.getHeight();
  })) << "nothing shows that there are more";
  const auto hidden = "send " + juce::String(last);
  EXPECT_FALSE(in_sight(hidden));
  const auto over = mixer.getLocalPoint(&Of(1, "send 3"), juce::Point(5, 5));
  const int x = strip.getX();
  Wheel(over, 0.0f, -100.0f);
  EXPECT_TRUE(in_sight(hidden));
  EXPECT_FALSE(in_sight("send 3"));
  EXPECT_EQ(strip.getX(), x);
  mixer.setSize(mixer.getWidth(), 100 * kGrid);
  EXPECT_TRUE(in_sight(hidden) && in_sight("send 3"));
}

TEST_F(MixerTest, NothingTakesTheKeys) {
  for (const char* const id :
       {"instrument", "add", "out", "pan", "volume", "mute", "solo", "send 3"})
    EXPECT_FALSE(Of<juce::Component>(1, id).getWantsKeyboardFocus()) << id;
}

TEST_F(MixerTest, TheMeterMovesWithTheSound) {
  mixer.Tick();
  audio::testing::Repaints quiet(StripOf(2)), loud(Of(1, "volume"));
  levels[1] = -6.0f;
  mixer.Tick();
  EXPECT_EQ(loud.count(), 1);
  mixer.Tick();
  EXPECT_EQ(loud.count(), 1);  // Nothing has moved.
  EXPECT_EQ(quiet.count(), 0);
}

// Each note that is recorded changes the song.
TEST_F(MixerTest, IsNotDrawnAgainForWhatItDoesNotShow) {
  audio::testing::Repaints repaints(StripOf(2)), all(mixer);
  session.Edit("slower", [](auto& song) { song.tempo = {{0, 100}}; });
  mixer.Tick();
  EXPECT_EQ(repaints.count(), 0);
  EXPECT_EQ(all.count(), 0);
  session.Edit("naming", [](auto& song) { song.tracks[1].name = "Lead"; });
  EXPECT_EQ(repaints.count(), 1);
  session.Solo(1, true);  // Which silences it.
  EXPECT_EQ(repaints.count(), 2);
}

// As it is under the tracks in the smallest window.
TEST_F(MixerTest, HasARowOfEachAtItsLeast) {
  session.Edit("effects", [](auto& song) {
    for (int id = 20; id < 24; ++id)
      song.tracks[0].effects.push_back({id, project::Describe(Plugin("Echo", false))});
  });
  mixer.SetTop(Mixer::kDivider);
  mixer.setSize(10 * Mixer::kStrip, Mixer::kLeast);
  for (const char* const pane : {"effects", "sends"}) {
    const auto& it = Of<juce::Component>(1, pane);
    const auto first = it.getChildren();
    EXPECT_TRUE(std::ranges::any_of(first, [&](const auto* each) {
      return each->getY() == 0 && it.getLocalBounds().contains(each->getBounds());
    })) << pane;
  }
  EXPECT_GE(Of(1, "volume").getHeight(), 9 * kGrid);
  EXPECT_EQ(StripOf(1).getY(), Mixer::kDivider);
}

TEST_F(MixerTest, SaysHowLoudATrackHasBeen) {
  const auto says = [&](int track) { return Of<juce::Button>(track, "peak").getTitle(); };
  levels = {{1, -6.0f}, {engine::kMix, 3.5f}};
  mixer.Tick();
  EXPECT_EQ(says(1), "Peak: -6.0 dB");
  EXPECT_EQ(says(2), "Peak: -inf dB");
  EXPECT_EQ(says(engine::kMix), "Peak: +3.5 dB");
  int forgets = 0;
  mixer.on_forget = [&] { ++forgets; };
  auto& peak = Of<juce::Button>(2, "peak");
  EXPECT_EQ(StripOf(2).getComponentAt(peak.getBounds().getCentre()), &peak);
  peak.onClick();
  EXPECT_EQ(forgets, 1);
  audio::testing::Repaints repaints(peak);
  mixer.Tick();
  EXPECT_EQ(repaints.count(), 0);
  levels[2] = -3.0f;
  mixer.Tick();
  EXPECT_EQ(repaints.count(), 1);
}

TEST_F(MixerTest, APeakOverFullScaleIsRed) {
  const auto red = [&](float level) {
    levels[1] = level;
    mixer.Tick();
    auto& peak = Of<juce::Button>(1, "peak");
    const auto image = peak.createComponentSnapshot(peak.getLocalBounds(), false, 1.0f);
    for (int y = 0; y < image.getHeight(); ++y)
      for (int x = 0; x < image.getWidth(); ++x)
        if (const auto pixel = image.getPixelAt(x, y);
            pixel.getAlpha() > 128 && 2 * pixel.getRed() > 3 * pixel.getGreen())
          return true;
    return false;
  };
  EXPECT_FALSE(red(-3.0f));
  EXPECT_FALSE(red(0.0f));
  EXPECT_TRUE(red(0.5f));
}

TEST_F(MixerTest, TheMeterIsRedOnlyOverFullScale) {
  auto& fader = Of<Fader>(1, "volume");
  fader.setValue(fader.getMinimum(), juce::dontSendNotification);  // So that its thumb is away.
  const auto at = [&](float level, double decibels) {
    levels[1] = level;
    mixer.Tick();
    const auto image = fader.createComponentSnapshot(fader.getLocalBounds(), false, 1.0f);
    return image.getPixelAt(fader.getWidth() / 2,
                            juce::roundToInt(fader.getPositionOfValue(decibels)));
  };
  const auto& theme = audio::look::kSlate;
  EXPECT_EQ(at(-24.0f, -12), theme.well);
  EXPECT_EQ(at(-3.0f, -12), theme.caps[2]);
  EXPECT_EQ(at(-1.0f, -4), theme.caps[1]);
  EXPECT_EQ(at(-1.0f, 3), theme.well);
  EXPECT_EQ(at(6.0f, 3), theme.caps[0]);
}

TEST_F(MixerTest, FadersShowInEveryTheme) {
  auto& fader = Of<Fader>(1, "volume");
  for (const auto* const theme : {&audio::look::kSlate, &audio::look::kChalk}) {
    audio::look::LookAndFeel look(*theme);
    fader.setLookAndFeel(&look);
    const auto at = [&](double value, double decibels, int below = 0) {
      fader.setValue(value, juce::dontSendNotification);
      return fader.createComponentSnapshot(fader.getLocalBounds(), false, 1.0f)
          .getPixelAt(fader.getWidth() / 2,
                      juce::roundToInt(fader.getPositionOfValue(decibels)) + below);
    };
    levels[1] = -100.0f;
    mixer.Tick();
    const auto groove = at(fader.getMinimum(), -12.0);
    levels[1] = 6.0f;
    mixer.Tick();
    for (const double decibels : {-12.0, -4.0, 3.0})
      EXPECT_GE(audio::testing::Contrast(at(fader.getMinimum(), decibels), groove), 3.0f)
          << decibels;
    for (const bool enabled : {false, true}) {
      fader.setEnabled(enabled);
      EXPECT_GE(audio::testing::Contrast(at(0.0, 0.0, 3), groove), 3.0f) << enabled;
    }
    fader.setLookAndFeel(nullptr);
  }
}

TEST_F(MixerTest, TheScaleIsDrawnBesideTheFader) {
  auto& strip = StripOf(1);
  const auto& fader = Of<Fader>(1, "volume");
  const auto image = strip.createComponentSnapshot(strip.getLocalBounds(), false, 1.0f);
  const auto lit = [&](int x, int y) { return image.getPixelAt(x, y).getBrightness(); };
  int drawn = 0;
  for (const auto& [mark, at] : fader.Marks()) {
    if (std::abs(at - fader.getPositionOfValue(fader.getValue())) < 4) continue;  // Its thumb.
    const int x = fader.getX(), y = fader.getY() + at;
    EXPECT_GT(lit(x, y), lit(x, y + 3) + 0.2f) << mark;
    int text = 0;
    for (int across = kGrid; across < x - 4; ++across)
      text += lit(across, y) > lit(x, y + 3) + 0.2f;
    EXPECT_GT(text, 0) << mark;
    ++drawn;
  }
  EXPECT_GE(drawn, 2);
}

TEST_F(MixerTest, AFaderHasItsScaleAtAnyHeight) {
  for (const int tall : {static_cast<int>(Mixer::kLeast), 400, 900}) {
    mixer.setSize(mixer.getWidth(), tall);
    const auto& fader = Of<Fader>(1, "volume");
    auto marks = fader.Marks();
    std::ranges::sort(marks, {}, &std::pair<int, int>::second);
    EXPECT_GE(marks.size(), tall < 400 ? 3u : 6u) << tall;
    EXPECT_EQ(std::ranges::count(marks, 0, &std::pair<int, int>::first), 1);
    for (size_t i = 0; i < marks.size(); ++i) {
      EXPECT_TRUE(fader.getRange().contains(marks[i].first) || marks[i].first == fader.getMaximum())
          << marks[i].first;
      EXPECT_EQ(marks[i].second, juce::roundToInt(fader.getPositionOfValue(marks[i].first)));
      if (i > 0) {
        EXPECT_GE(marks[i].second - marks[i - 1].second, 2 * kGrid) << tall;
        EXPECT_LT(marks[i].first, marks[i - 1].first);
      }
    }
  }
}

}  // namespace
}  // namespace studio
