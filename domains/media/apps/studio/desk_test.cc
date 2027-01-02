#include "domains/media/apps/studio/desk.h"

#include <fcntl.h>
#include <gtest/gtest.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <functional>
#include <thread>
#include <vector>

#include "domains/media/apps/studio/appearance.h"
#include "domains/media/apps/studio/meter.h"
#include "domains/media/apps/studio/slots.h"
#include "domains/media/libs/audio/testing/contrast.h"
#include "domains/media/libs/audio/testing/repaints.h"
#include "domains/media/libs/engine/testing/faults.h"
#include "domains/media/libs/engine/testing/screen.h"
#include "domains/media/libs/engine/testing/wav.h"

#undef KeyPress  // X's, and not JUCE's.

namespace studio {
namespace {

juce::File Runfile(const char* variable) {
  return juce::File::getCurrentWorkingDirectory().getChildFile(std::getenv(variable));
}

struct Item {
  juce::String text;
  bool enabled, ticked;
  std::function<void()> action;
};
std::vector<Item> Items(const juce::PopupMenu& menu, const juce::String& under = {}) {
  std::vector<Item> items;
  for (juce::PopupMenu::MenuItemIterator each(menu); each.next();) {
    const auto& item = each.getItem();
    if (item.subMenu != nullptr)
      for (auto& inner : Items(*item.subMenu, item.text + "/")) items.push_back(inner);
    else if (!item.isSeparator)
      items.push_back({under + item.text, item.isEnabled, item.isTicked, item.action});
  }
  return items;
}

// Of all of the song, from 0 to 1.
float Level(Desk& desk) {
  return std::min(1.0f - desk.arrangement().heads().level(engine::kMix) / Meter::kQuietest, 1.0f);
}

class DeskTest : public ::testing::Test {
 protected:
  DeskTest() {
    setenv("KEYBOARD", "/dev/null", 0);
    session.on_change = transport.on_change = [this] { desk.Refresh(); };

    juce::VST3PluginFormatHeadless format;
    for (const char* const each : {"FAULTY", "EXAMPLE", "FAULTY_EFFECT"})
      format.findAllTypesForFile(found, Runfile(each).getFullPathName());
  }
  void Install() {
    session.SetInstalled({*found[0], *found[1], *found[2]});
    session.SetInstrument(*found[1]);
    ASSERT_TRUE(Until([&] { return session.playing(); }));
  }
  [[nodiscard]] bool Until(const std::function<bool()>& so, int seconds = 30) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    while (std::chrono::steady_clock::now() < end) {
      if (so()) return true;
      session.engine().Tick();
      desk.Tick();
      std::this_thread::sleep_for(std::chrono::milliseconds(engine::Engine::kTickMs));
    }
    return false;
  }
  void ExpectRoom();
  // Of the first track.
  juce::String Instrument() { return Slot("instrument").getTitle(); }
  Device& Slot(const char* id) {
    return dynamic_cast<Device&>(
        *desk.arrangement().heads().getChildComponent(0)->findChildWithID(id));
  }
  juce::Button& Restart() {
    return dynamic_cast<juce::Button&>(*desk.footer().findChildWithID("turn on"));
  }
  // Of the first track, with the faulty plug-in on it.
  Lane& OpenLane() {
    session.SetInstrument(*found[0]);
    EXPECT_TRUE(Until([&] { return session.instrument()->name == "Faulty" && session.playing(); }));
    auto* const head = desk.arrangement().heads().getChildComponent(0);
    dynamic_cast<juce::Button&>(*head->findChildWithID("automation")).onClick();
    return dynamic_cast<Lane&>(*desk.arrangement().findChildWithID("lanes")->getChildComponent(0));
  }
  static juce::MouseEvent Event(Lane& lane, juce::Point<int> at, juce::Point<int> from) {
    const auto now = juce::Time::getCurrentTime();
    return {juce::Desktop::getInstance().getMainMouseSource(),
            at.toFloat(),
            juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier),
            0.0f,
            0.0f,
            0.0f,
            0.0f,
            0.0f,
            &lane,
            &lane,
            now,
            from.toFloat(),
            now,
            1,
            at != from};
  }
  static void Click(Lane& lane, double beat) {
    const auto at = lane.PlaceOf({static_cast<engine::Tick>(beat * engine::kTicksPerBeat), 0.5f});
    lane.mouseDown(Event(lane, at, at));
    lane.mouseUp(Event(lane, at, at));
  }
  // Until the plug-in has handed over its settings, which takes a while.
  void Replace() {
    session.Play(juce::MidiMessage::noteOn(1, engine::testing::kSlowWhenAsked, juce::uint8{100}));
    EXPECT_FALSE(Until([] { return false; }, 1));
    session.SetInstrument(*found[1]);
    ASSERT_EQ(session.instrument()->name, "Faulty");
  }
  void Choose(const juce::PopupMenu& menu, const juce::String& text) {
    for (const auto& item : Items(menu))
      if (item.text == text) return item.action();
    ADD_FAILURE() << "no " << text;
  }

  const juce::ScopedJuceInitialiser_GUI juce_;
  juce::OwnedArray<juce::PluginDescription> found;
  Session session{Runfile("SILENT_ENGINE"),
                  juce::File(::testing::TempDir()).getChildFile("Untitled.mqstudio")};
  Transport transport{session};
  Desk desk{session, transport};
};

TEST_F(DeskTest, ShowsTheInstrumentAndHowItIsDoing) {
  desk.Refresh();
  EXPECT_EQ(Instrument(), "+ Instrument");
  EXPECT_EQ(desk.footer().getTitle(), "Scanning plug-ins");
  Install();
  EXPECT_EQ(Instrument(), "Example");
  EXPECT_FALSE(Restart().isVisible());
  EXPECT_EQ(desk.footer().getTitle(), "");
  auto& status = dynamic_cast<juce::Button&>(*desk.bar().findChildWithID("status"));
  EXPECT_TRUE(Until([&] { return status.getTooltip().contains("Output: Speakers"); }));
}

TEST_F(DeskTest, SaysHowFarItIsWithThePluginsUnderTheSong) {
  const auto drawn = [&] {
    return desk.footer().createComponentSnapshot(desk.footer().getLocalBounds(), true, 1.0f);
  };
  const auto lit = [&](const juce::Image& picture) {
    int count = 0;
    for (int x = picture.getWidth() / 2; x < picture.getWidth(); ++x)
      for (int y = 0; y < picture.getHeight(); ++y)
        count += picture.getPixelAt(x, y).getAlpha() > 99;
    return count;
  };
  desk.Refresh();
  const int before = lit(drawn());
  desk.footer().ShowProgress("Scanning plug-ins, 42 of 310");
  EXPECT_GT(lit(drawn()), before + 50);
  desk.footer().ShowProgress({});
  EXPECT_EQ(lit(drawn()), before);
}

TEST_F(DeskTest, AFaderMovesAlongItsCurveAsTheSongPlays) {
  Install();
  session.Edit("a curve", [](auto& song) {
    song.tracks[0].curves.pan = {{0, 0.0f}, {960, 0.5f}, {960'000, 1.0f}};
  });
  const auto* const head = desk.arrangement().heads().getChildComponent(0);
  auto& pan = dynamic_cast<juce::Slider&>(*head->findChildWithID("pan"));
  EXPECT_EQ(pan.getValue(), 0.0);
  transport.Play();
  EXPECT_TRUE(Until([&] { return pan.getValue() >= 0.5; }));
}

TEST_F(DeskTest, TheMixerMovesWithTheSongAndTheSound) {
  Install();
  const int track = session.track();
  session.AddBus();
  const int bus = session.track();
  session.SetSend(track, bus, 0.0);
  session.Edit("curves", [&](auto& song) {
    auto& its = *project::Find(song, track);
    its.curves.pan = its.sends[0].curve = {{0, 0.0f}, {960, -1.0f}, {960'000, -1.0f}};
  });
  desk.arrangement().Show(Layout::kMixer);
  auto& strip = *desk.arrangement().mixer().findChildWithID("strip " + juce::String(track));
  auto& pan = dynamic_cast<juce::Slider&>(*strip.findChildWithID("pan"));
  auto& knob = dynamic_cast<juce::Slider&>(
      *strip.findChildWithID("sends")->findChildWithID("send " + juce::String(bus)));
  EXPECT_EQ(knob.getValue(), 0.0);
  transport.Play();
  EXPECT_TRUE(Until([&] { return pan.getValue() == -1.0 && knob.getValue() == -1.0; }));
  transport.Stop();
  session.Select(track);
  audio::testing::Repaints repaints(*strip.findChildWithID("volume"));
  session.Play(juce::MidiMessage::noteOn(1, 60, juce::uint8{100}));
  EXPECT_TRUE(Until([&] { return repaints.count() > 0; }));
}

TEST_F(DeskTest, TheMixerWaitsWhileTheRollIsOverIt) {
  Install();
  session.Edit("a clip and a curve", [](auto& song) {
    auto& its = song.tracks[0];
    its.clips = {{.id = 9, .name = "", .length = 3840, .notes = {}}};
    its.places = {{9, 0, 3840}};
    its.curves.pan = {{0, 0.0f}, {960, -1.0f}, {960'000, -1.0f}};
  });
  auto& view = desk.arrangement();
  view.Show(Layout::kBoth);
  const auto& pan = dynamic_cast<const juce::Slider&>(
      *view.mixer().findChildWithID("strip 1")->findChildWithID("pan"));
  view.roll().Open({1, {9, 0, 3840}});
  transport.Play();
  ASSERT_TRUE(Until([&] { return transport.position() > 1920; }));
  EXPECT_EQ(pan.getValue(), 0.0);
  view.ShowNotes(false);
  EXPECT_TRUE(Until([&] { return pan.getValue() == -1.0; }));
}

TEST_F(DeskTest, AKnobIsHeardWhileItIsTurned) {
  Install();
  const int track = session.track();
  session.AddBus();
  const int bus = session.track();
  session.Select(track);
  desk.arrangement().Show(Layout::kMixer);
  const auto& heads = desk.arrangement().heads();
  const auto loud = [&] { return heads.level(bus) > -30.0f; };
  const auto knob = [&]() -> juce::Slider& {
    auto& strip = *desk.arrangement().mixer().findChildWithID("strip " + juce::String(track));
    return dynamic_cast<juce::Slider&>(
        *strip.findChildWithID("sends")->findChildWithID("send " + juce::String(bus)));
  };
  session.Play(juce::MidiMessage::noteOn(1, 60, juce::uint8{100}));
  ASSERT_TRUE(Until([&] { return heads.level(track) > -20.0f; }));
  EXPECT_FALSE(loud());
  const auto turn = [&] {
    knob().startedDragging();
    knob().setValue(0.0, juce::sendNotificationSync);
    EXPECT_TRUE(Until(loud));
  };
  turn();
  EXPECT_TRUE(project::Find(session.song(), track)->sends.empty());
  knob().stoppedDragging();
  knob().onDragEnd();
  session.Undo();  // Which is heard, as the drag is over.
  EXPECT_TRUE(Until([&] { return !loud(); }));
  // By keys, with the mouse still down, its knob goes and comes back.
  turn();
  session.SetOut(track, bus);
  session.Undo();
  EXPECT_TRUE(Until([&] { return !loud(); }));
}

TEST_F(DeskTest, AFaderStaysWhereTheSoundIsOnceTheSongStops) {
  Install();
  session.Edit("a curve", [](auto& song) {
    song.tracks[0].curves.pan = {{0, 0.0f}, {960, 0.5f}, {960'000, 0.5f}};
  });
  const auto* const head = desk.arrangement().heads().getChildComponent(0);
  auto& pan = dynamic_cast<juce::Slider&>(*head->findChildWithID("pan"));
  transport.Play();
  ASSERT_TRUE(Until([&] { return pan.getValue() == 0.5; }));
  transport.Stop();
  transport.GoTo(0);
  EXPECT_FALSE(Until([&] { return pan.getValue() != 0.5; }, 1));
}

TEST_F(DeskTest, ALaneIsForAnyParameterThatThePluginOffers) {
  Install();
  auto& lane = OpenLane();
  const auto* const head = desk.arrangement().heads().getChildComponent(0);
  auto& chooser = dynamic_cast<juce::Button&>(*head->findChildWithID("lane"));
  auto& rows = desk.arrangement().rows();
  EXPECT_EQ(chooser.getTitle(), "Automation: Volume");
  Choose(LaneMenu(session, rows, 1), "Faulty/Level");
  const auto target = rows.Shown(session.song(), 1);
  EXPECT_EQ(NameOf(session, target), (Name{"Level", "Faulty"}));
  EXPECT_EQ(chooser.getTitle(), "Automation: Faulty Level");
  Click(lane, 4);
  ASSERT_EQ(session.instrument()->curves.size(), 1u);
  EXPECT_EQ(session.instrument()->curves.begin()->first, target.parameter);
}

TEST_F(DeskTest, ALaneKeepsItsParameterWhileItsPluginLoads) {
  Install();
  OpenLane();
  const auto& rows = desk.arrangement().rows();
  Choose(LaneMenu(session, desk.arrangement().rows(), 1), "Faulty/Level");
  const auto target = rows.Shown(session.song(), 1);
  ASSERT_EQ(target.kind, Target::Kind::kParameter);
  session.SetInstrument(*found[1]);
  ASSERT_TRUE(Until([&] { return session.instrument()->name == "Example"; }));
  EXPECT_EQ(rows.Shown(session.song(), 1), Target());  // Even if it has the same ID for another.
  session.Undo();
  ASSERT_TRUE(Until([&] { return session.instrument()->name == "Faulty"; }));
  ASSERT_FALSE(session.playing());
  EXPECT_EQ(rows.Shown(session.song(), 1), target);
}

TEST_F(DeskTest, APointDrawnAsAnotherInstrumentComesIsNotForThatOne) {
  Install();
  auto& lane = OpenLane();
  Choose(LaneMenu(session, desk.arrangement().rows(), 1), "Faulty/Level");
  Click(lane, 4);
  Replace();
  Click(lane, 8);
  ASSERT_TRUE(Until([&] { return session.instrument()->name == "Example"; }));
  EXPECT_TRUE(session.instrument()->curves.empty());
}

TEST_F(DeskTest, PointsDrawnAsAnotherInstrumentComesAreAllKept) {
  Install();
  auto& lane = OpenLane();
  Replace();
  Click(lane, 4);
  desk.Refresh();
  Click(lane, 8);
  ASSERT_TRUE(Until([&] { return session.instrument()->name == "Example"; }));
  EXPECT_EQ(session.song().tracks[0].curves.volume.size(), 2u);
}

// Or it would be for the instrument of the one that was chosen.
TEST_F(DeskTest, ATrackThatHasToWaitAsksForNoInstrument) {
  Install();
  OpenLane();
  auto& heads = desk.arrangement().heads();
  auto& mixer = desk.arrangement().mixer();
  int asked = 0;
  heads.show = mixer.show = [&](auto, auto*) { ++asked; };
  Replace();
  ASSERT_TRUE(session.waits());
  const auto click = [](juce::Component& on, juce::Point<int> at) {
    const auto now = juce::Time::getCurrentTime();
    on.mouseDown({juce::Desktop::getInstance().getMainMouseSource(), at.toFloat(),
                  juce::ModifierKeys::leftButtonModifier, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &on, &on,
                  now, at.toFloat(), now, 1, false});
  };
  // Under the track, its lane and the main one.
  click(heads, {20, 3 * Heads::kRow + 5});
  desk.arrangement().Show(Layout::kMixer);
  click(mixer, {Mixer::kStrip + 20, Mixer::kTop + audio::look::kGrid});
  EXPECT_EQ(session.song().tracks.size(), 1u);
  EXPECT_EQ(asked, 0);
  ASSERT_TRUE(Until([&] { return session.song().tracks.size() == 3; }));
  EXPECT_EQ(asked, 0);
}

TEST_F(DeskTest, TheViewStaysWhileAPointIsDragged) {
  Install();
  auto& lane = OpenLane();
  session.Edit("faster", [](auto& song) { song.tempo = {{0, 999.0}}; });
  auto& view = desk.arrangement();
  const double left = view.TickAt(Arrangement::kHeads);
  const auto at = lane.PlaceOf({engine::kTicksPerBeat, 0.0f});
  lane.mouseDown(Event(lane, at, at));
  transport.Play();
  ASSERT_TRUE(Until([&] { return view.XOf(transport.position()) > view.getWidth() + 100; }));
  EXPECT_EQ(view.TickAt(Arrangement::kHeads), left);
  lane.mouseUp(Event(lane, at, at));
  EXPECT_TRUE(Until([&] { return view.TickAt(Arrangement::kHeads) > left; }));
}

TEST_F(DeskTest, GivesTheRoomOfABiggerWindowToTheSong) {
  desk.ShowPiano(true);
  auto& song = desk.arrangement();
  const auto before = song.getBounds();
  const auto keys = desk.keys().getHeight();
  desk.setSize(desk.getWidth() + 640, desk.getHeight() + 400);
  EXPECT_EQ(song.getBounds(),
            before.withWidth(before.getWidth() + 640).withHeight(before.getHeight() + 400));
  EXPECT_EQ(song.roll().getBounds(), song.getLocalBounds());
  EXPECT_EQ(desk.keys().getHeight(), keys);
  EXPECT_EQ(desk.keys().getBottom(), desk.footer().getY());
  EXPECT_EQ(desk.footer().getBottom(), desk.getHeight());
  EXPECT_EQ(desk.keys().getWidth(), desk.getWidth());
}

TEST_F(DeskTest, ThePianoGivesItsRoomToTheSongWhileItIsHidden) {
  Install();
  desk.ShowPiano(true);
  const int with = desk.arrangement().getHeight();
  std::vector<bool> said;
  desk.on_piano = [&](bool on) { said.push_back(on); };
  desk.ShowPiano(false);
  EXPECT_FALSE(desk.piano());
  EXPECT_FALSE(desk.keys().isVisible());
  EXPECT_EQ(desk.arrangement().getHeight(), with + Desk::kKeys);
  ExpectRoom();
  // The computer's keys still play.
  desk.keys().is_down = [](const juce::KeyPress& key) { return key.getKeyCode() == 'a'; };
  desk.keys().keyStateChanged(true, nullptr);
  EXPECT_TRUE(desk.keys().holding());
  desk.ShowPiano(true);
  EXPECT_TRUE(desk.piano());
  EXPECT_EQ(desk.arrangement().getHeight(), with);
  EXPECT_EQ(said, (std::vector<bool>{false, true}));
}

TEST_F(DeskTest, ThePianoRollHasThePlaceOfThePiano) {
  desk.ShowPiano(true);
  session.Edit("a clip", [](auto& song) {
    song.tracks[0].clips = {{.id = 9, .name = "", .length = 3840}};
    song.tracks[0].places = {{9, 0, 3840}};
  });
  auto& roll = desk.arrangement().roll();
  roll.Open({session.track(), {9, 0, 3840}});
  EXPECT_FALSE(desk.keys().isVisible());
  EXPECT_EQ(desk.arrangement().getBottom(), desk.footer().getY());
  EXPECT_TRUE(desk.piano());  // For when it is closed.
  roll.Close();
  EXPECT_TRUE(desk.keys().isVisible());
  EXPECT_EQ(desk.arrangement().getBottom(), desk.keys().getY());
}

TEST_F(DeskTest, HasRoomForEverythingAtAnySize) {
  const auto top = Slot("instrument").getBounds();
  for (const int more : {0, 640}) {
    desk.setSize(desk.getWidth() + more, desk.getHeight() + more);
    EXPECT_EQ(Slot("instrument").getBounds(), top);
    ExpectRoom();
  }
}

TEST_F(DeskTest, ManyEffectsLeaveTheSendsInSight) {
  session.AddBus();
  const int bus = session.track();
  session.Edit("effects", [&](auto& song) {
    for (int id = 20; id < 30; ++id)
      song.tracks[0].effects.push_back({id, project::Describe(*found[2])});
  });
  desk.arrangement().Show(Layout::kMixer);
  const auto& strip = *desk.arrangement().mixer().findChildWithID("strip 1");
  const auto& effects = *strip.findChildWithID("effects");
  // At the least size that the window can have.
  EXPECT_TRUE(effects.getLocalBounds().contains(effects.findChildWithID("effect 24")->getBounds()));
  const auto& rack = *strip.findChildWithID("sends");
  const auto* const send = rack.findChildWithID("send " + juce::String(bus));
  EXPECT_TRUE(rack.getLocalBounds().contains(send->getBounds()));
}

TEST_F(DeskTest, TheSmallestWindowHasRoomForTheMixerUnderTheTracks) {
  auto& view = desk.arrangement();
  view.Show(Layout::kBoth);
  EXPECT_GE(view.getHeight(), Arrangement::kLeast + Mixer::kLeast);
}

void DeskTest::ExpectRoom() {
  for (const auto* const each : desk.getChildren()) {
    // That goes over the rest.
    if (each->getComponentID() == "tips" || !each->isVisible()) continue;
    EXPECT_GE(each->getWidth(), 12 * audio::look::kGrid) << each->getComponentID();
    EXPECT_GE(each->getHeight(), Footer::kHeight) << each->getComponentID();
    EXPECT_TRUE(desk.getLocalBounds().contains(each->getBounds())) << each->getComponentID();
    for (const auto* const other : desk.getChildren())
      EXPECT_TRUE(other == each || !other->isVisible() ||
                  !other->getBounds().intersects(each->getBounds()));
  }
}

TEST_F(DeskTest, RecordsWhatIsTypedOntoTheTimeline) {
  Install();
  auto* const bar = desk.findChildWithID("bar");
  ASSERT_NE(bar, nullptr);
  auto* const record = dynamic_cast<audio::Key*>(bar->findChildWithID("record"));
  ASSERT_NE(record, nullptr);
  transport.SetCountsIn(false);
  record->onClick();
  EXPECT_TRUE(record->getToggleState());
  ASSERT_TRUE(Until([&] { return transport.position() > 0; }));
  bool down = true;
  desk.keys().is_down = [&](const juce::KeyPress& key) { return down && key.getKeyCode() == 'a'; };
  desk.keys().keyStateChanged(true, nullptr);
  EXPECT_FALSE(Until([] { return false; }, 1));
  down = false;
  desk.keys().keyStateChanged(false, nullptr);
  ASSERT_TRUE(Until([&] {
    transport.Tick();
    return !session.song().tracks[0].places.empty();
  }));
  record->onClick();
  EXPECT_FALSE(record->getToggleState());
}

TEST_F(DeskTest, OffersEveryInstrument) {
  Install();
  const auto items = Items(InstrumentsMenu(session, session.track()));
  ASSERT_EQ(items.size(), 2u);
  EXPECT_EQ(items[0].text, "MuchQ/Example");
  EXPECT_TRUE(items[0].ticked);
  EXPECT_FALSE(items[1].ticked);
  items[1].action();
  EXPECT_TRUE(Until([&] { return Instrument() == "Faulty"; }));
}

// As a modulator may well call itself an effect.
TEST_F(DeskTest, OffersEveryPluginToATrackThatMovesOthers) {
  auto reverb = *found[0];
  reverb.name = "Reverb";
  reverb.isInstrument = false;
  reverb.fileOrIdentifier = "/reverb";
  session.SetInstalled({*found[1], reverb});
  const auto names = [&] {
    std::vector<juce::String> all;
    for (const auto& item : Items(InstrumentsMenu(session, session.track())))
      all.push_back(item.text);
    return all;
  };
  EXPECT_EQ(names(), (std::vector<juce::String>{"MuchQ/Example"}));
  session.SetMover(true);
  EXPECT_EQ(names(), (std::vector<juce::String>{"MuchQ/Example", "MuchQ/Reverb"}));
  session.SetInstalled({reverb});
  EXPECT_EQ(names(), (std::vector<juce::String>{"MuchQ/Reverb"}));
}

TEST_F(DeskTest, AKeyPlaysAndTheMeterMoves) {
  Install();
  EXPECT_EQ(Level(desk), 0.0f);
  desk.keys().is_down = [](const juce::KeyPress& key) { return key.getKeyCode() == 'a'; };
  desk.keys().keyStateChanged(true, nullptr);
  EXPECT_TRUE(Until([&] { return Level(desk) > 0.1f; }));
  desk.keys().LetGo();
  EXPECT_TRUE(Until([&] { return Level(desk) < 0.01f; }));
}

TEST_F(DeskTest, SaysWhatIsUnderTheMouse) {
  auto* const tips = dynamic_cast<juce::TooltipWindow*>(desk.findChildWithID("tips"));
  ASSERT_NE(tips, nullptr);
  tips->displayTip({500, 200}, "Mute");
  EXPECT_TRUE(tips->isVisible());
  EXPECT_TRUE(desk.getLocalBounds().contains(tips->getBounds()));
}

TEST_F(DeskTest, EachTrackHasAMeterThatFollowsItsVolume) {
  Install();
  const auto& heads = desk.arrangement().heads();
  const int track = session.track();
  session.Play(juce::MidiMessage::noteOn(1, 60, juce::uint8{100}));
  EXPECT_TRUE(Until([&] { return heads.level(track) > -20.0f; }));
  EXPECT_TRUE(Until([&] { return heads.level(engine::kMix) > -20.0f; }));
  auto* const volume =
      dynamic_cast<juce::Slider*>(desk.arrangement()
                                      .findChildWithID("heads")
                                      ->findChildWithID("track " + juce::String(track))
                                      ->findChildWithID("volume"));
  // As a drag does, which is heard before it is an edit.
  volume->startedDragging();
  volume->setValue(-40.0, juce::sendNotificationSync);
  EXPECT_TRUE(Until([&] { return heads.level(track) < -40.0f && Level(desk) < 1.0f / 3; }));
  EXPECT_GT(heads.level(track), Meter::kQuietest);
  EXPECT_EQ(session.undoes(), "Load Example");
  volume->stoppedDragging();
  volume->onDragEnd();
  EXPECT_EQ(session.undoes(), "Change Volume");
  session.Undo();  // Which is heard, as the drag is over.
  EXPECT_TRUE(Until([&] { return heads.level(track) > -20.0f; }));
  // It is drawn as it moves, unless the notes are in front of it.
  session.Edit("a clip", [](auto& song) {
    song.tracks[0].clips = {{.id = 9, .name = "", .length = 3840}};
    song.tracks[0].places = {{9, 0, 3840}};
  });
  audio::testing::Repaints repaints(*volume);
  auto& roll = desk.arrangement().roll();
  roll.Open({track, {9, 0, 3840}});
  ASSERT_TRUE(roll.isVisible());
  const auto moves = [&](double to, const auto& there) {
    session.TryMix(track, {.volume = to});
    EXPECT_TRUE(Until([&] { return there(heads.level(track)); }));
  };
  const int before = repaints.count();
  moves(-40.0, [](float level) { return level < -40.0f; });
  EXPECT_EQ(repaints.count(), before);
  roll.Close();
  ASSERT_FALSE(roll.isVisible());
  moves(0.0, [](float level) { return level > -20.0f; });
  EXPECT_GT(repaints.count(), before);
  session.AddTrack();
  session.Solo(session.track(), true);
  EXPECT_TRUE(Until([&] { return heads.level(track) == Meter::kQuietest; }));
}

TEST_F(DeskTest, KeepsPeaksUntilTheyAreClickedOrTheSongPlays) {
  Install();
  auto& view = desk.arrangement();
  const int track = session.track();
  const auto top = [&](int of) { return view.heads().meter(of).top(); };
  const auto sound = [&] {
    session.Play(juce::MidiMessage::noteOn(1, 60, juce::uint8{100}));
    ASSERT_TRUE(Until([&] { return top(track) > -20.0f && top(engine::kMix) > -20.0f; }));
    session.Play(juce::MidiMessage::noteOff(1, 60));
    ASSERT_TRUE(Until([&] { return view.heads().level(engine::kMix) == Meter::kQuietest; }));
    EXPECT_GT(top(track), -20.0f);
  };
  sound();
  view.mixer().on_forget();
  EXPECT_EQ(top(track), Meter::kQuietest);
  EXPECT_EQ(top(engine::kMix), Meter::kQuietest);
  sound();
  transport.Play();
  EXPECT_TRUE(Until([&] { return top(track) == Meter::kQuietest; }));
  sound();  // Which is kept as it plays, and after it.
  transport.Stop();
  const auto stopped = juce::Time::getMillisecondCounter();
  EXPECT_TRUE(Until([&] { return juce::Time::getMillisecondCounter() > stopped + 200; }));
  EXPECT_GT(top(track), -20.0f);
}

TEST_F(DeskTest, NoPeakIsOfWhatWasBeforeIt) {
  Install();
  auto& view = desk.arrangement();
  const auto top = [&] { return view.heads().meter(engine::kMix).top(); };
  // That no meter has taken yet, as none ticks while this sleeps.
  const auto sound = [&] {
    session.Play(juce::MidiMessage::noteOn(1, 60, juce::uint8{100}));
    juce::Thread::sleep(300);
    session.Play(juce::MidiMessage::noteOff(1, 60));
    juce::Thread::sleep(1200);
  };
  const auto tick = [&] {
    const auto from = juce::Time::getMillisecondCounter();
    ASSERT_TRUE(Until([&] { return juce::Time::getMillisecondCounter() > from + 200; }));
  };
  sound();
  tick();
  ASSERT_GT(top(), -20.0f);
  sound();
  view.mixer().on_forget();
  tick();
  EXPECT_LT(top(), -40.0f);
  sound();
  session.New();
  tick();
  EXPECT_LT(top(), -40.0f);
}

TEST_F(DeskTest, ANoteIsHeardWhileTheMouseIsDownOnIt) {
  Install();
  session.Edit("a clip", [](auto& song) {
    song.tracks[0].clips = {{.id = 9, .name = "", .length = 3840}};
    song.tracks[0].places = {{9, 0, 3840}};
  });
  auto& roll = desk.arrangement().roll();
  roll.Open({session.track(), {9, 0, 3840}});
  const auto event = [&](int x, int clicks) {
    const auto now = juce::Time::getCurrentTime();
    const auto at = juce::Point(x, roll.YOf(60) + 5).toFloat();
    return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), at,
                            juce::ModifierKeys::leftButtonModifier, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                            &roll, &roll, now, at, now, clicks, false);
  };
  // On the piano beside it, then in the clip, where the first adds one and the next is on it.
  const int there = roll.XOf(0) + 20;
  for (const auto& [x, clicks] : {std::pair{10, 1}, {there, 2}, {there, 1}}) {
    roll.mouseDown(event(x, clicks));
    EXPECT_TRUE(Until([&] { return Level(desk) > 0.1f; }));
    roll.mouseUp(event(x, clicks));
    EXPECT_TRUE(Until([&] { return Level(desk) < 0.01f; }));
  }
}

// Otherwise each edit would be made to the notes that the last one had yet to change.
TEST_F(DeskTest, NoNotesChangeWhileAPluginHandsOver) {
  Install();
  session.Edit("a clip", [](auto& song) {
    song.tracks[0].clips = {
        {.id = 9, .name = "", .length = 3840, .notes = std::vector<engine::Note>{{10, 960}}}};
    song.tracks[0].places = {{9, 0, 3840}};
  });
  auto& roll = desk.arrangement().roll();
  roll.Open({session.track(), {9, 0, 3840}});
  const auto* const other = session.instrument()->name == found[0]->name ? found[1] : found[0];
  session.SetInstrument(*other);
  ASSERT_TRUE(session.waits());
  roll.ChooseAll();
  roll.Quantize();
  roll.Delete();
  roll.Cut();
  roll.Paste();
  roll.Duplicate();
  roll.Nudge(1, 0);
  EXPECT_EQ(roll.chosen().size(), 1u);
  ASSERT_TRUE(Until([&] { return !session.waits(); }));
  EXPECT_EQ(*session.song().tracks[0].clips[0].notes, (std::vector<engine::Note>{{10, 960}}));
  roll.Quantize();
  EXPECT_EQ(session.song().tracks[0].clips[0].notes->at(0).start, 0);
}

TEST_F(DeskTest, TurnsOnAPluginThatCrashed) {
  Install();
  session.SetInstrument(*found[0]);
  ASSERT_TRUE(Until([&] { return Instrument() == "Faulty" && session.playing(); }));
  session.Play(juce::MidiMessage::noteOn(1, engine::testing::kAborts, juce::uint8{100}));
  ASSERT_TRUE(Until([&] { return Restart().isVisible(); }));
  EXPECT_EQ(desk.footer().getTitle(), "Faulty crashed");
  EXPECT_GE(Restart().getWidth(), 8 * audio::look::kGrid);
  EXPECT_TRUE(desk.footer().getLocalBounds().contains(Restart().getBounds()));
  Restart().onClick();
  EXPECT_TRUE(Until([&] { return session.playing(); }));
  EXPECT_FALSE(Restart().isVisible());
}

TEST_F(DeskTest, AddsAnEffectAndTurnsItOnAfterACrash) {
  Install();
  session.SetInstrument(*found[0]);
  ASSERT_TRUE(Until([&] { return Instrument() == "Faulty" && session.playing(); }));
  session.Select(engine::kMix);
  Choose(EffectsMenu(session, session.shown()), "MuchQ/" + found[2]->name);
  const int id = session.song().effects.at(0).id;
  ASSERT_TRUE(Until([&] { return session.playing(id); }));
  EXPECT_TRUE(Items(EffectMenu(session, id))[0].enabled);  // Its editor.
  session.Edit("louder", [](auto& song) { song.tracks[0].mix.volume = 6.0; });
  session.Play(juce::MidiMessage::noteOn(1, engine::testing::kTurnsUp, juce::uint8{100}));
  session.Play(juce::MidiMessage::noteOn(1, 60, juce::uint8{100}));
  ASSERT_TRUE(Until([&] { return Restart().isVisible(); }));
  EXPECT_EQ(desk.footer().getTitle(), found[2]->name + " crashed. Main is silent");
  Restart().onClick();
  EXPECT_TRUE(Until([&] { return session.playing(id); }));
  EXPECT_FALSE(Restart().isVisible());
}

TEST_F(DeskTest, OffersASidechainToWhatHasAUseForOne) {
  Install();
  session.SetInstrument(*found[0]);
  ASSERT_TRUE(Until([&] { return Instrument() == "Faulty" && session.playing(); }));
  session.AddBus();
  session.DeleteTrack();
  session.DeleteTrack();
  ASSERT_TRUE(Until([&] { return session.song().tracks.empty(); }));
  session.AddTrack();
  Choose(EffectsMenu(session, session.shown()), "MuchQ/" + found[2]->name);
  const int id = session.song().tracks.at(0).effects.at(0).id;
  ASSERT_TRUE(Until([&] { return session.playing(id); }));
  bool offered = false;
  const auto menu = EffectMenu(session, id);
  for (juce::PopupMenu::MenuItemIterator each(menu); each.next();)
    offered |= each.getItem().text == "Sidechain: None" && each.getItem().isEnabled;
  EXPECT_TRUE(offered);
  // This one has none.
  session.AddEffect(session.track(), *found[0]);
  const int none = session.song().tracks.at(0).effects.at(1).id;
  ASSERT_TRUE(Until([&] { return session.playing(none); }));
  const auto without = EffectMenu(session, none);
  for (juce::PopupMenu::MenuItemIterator each(without); each.next();)
    EXPECT_FALSE(each.getItem().text.startsWith("Sidechain"));
}

TEST_F(DeskTest, TheFooterSaysHowTheTrackIsAndTheBarHowStudioIs) {
  Install();
  EXPECT_EQ(desk.footer().getTitle(), "");
  const auto picture = [&] {
    juce::MemoryOutputStream to;
    juce::PNGImageFormat().writeImageToStream(
        desk.footer().createComponentSnapshot(desk.footer().getLocalBounds()), to);
    return to.getMemoryBlock();
  };
  const auto blank = picture();
  audio::testing::Repaints repaints(desk.footer());
  session.Edit("renaming", [](auto& song) { song.tracks[0].name = "Lead"; });
  EXPECT_EQ(repaints.count(), 0);
  session.Edit("muting", [](auto& song) { song.tracks[0].mix.mute = true; });
  EXPECT_EQ(desk.footer().getTitle(), "Lead is muted");
  EXPECT_EQ(repaints.count(), 1);
  EXPECT_NE(picture(), blank);
  const auto fine = [&] { return desk.bar().status().matchesWildcard("CPU *%  48 kHz", false); };
  EXPECT_TRUE(Until(fine)) << desk.bar().status();
  session.Select(engine::kMix);
  EXPECT_EQ(desk.footer().getTitle(), "");
  EXPECT_TRUE(fine()) << desk.bar().status();
}

TEST_F(DeskTest, TheBarShowsHowMuchOfTheComputerItTakes) {
  Install();
  session.SetInstrument(*found[0]);
  ASSERT_TRUE(Until([&] { return Instrument() == "Faulty" && session.playing(); }));
  const auto load = [&] {
    return desk.bar().status().fromFirstOccurrenceOf("CPU ", false, false).getIntValue();
  };
  EXPECT_TRUE(Until([&] { return load() < 90; }));
  const auto tip = [&] {
    return dynamic_cast<juce::Button&>(*desk.bar().findChildWithID("status")).getTooltip();
  };
  const auto before = tip();
  // In the middle of its meter.
  auto& status = *desk.bar().findChildWithID("status");
  const auto half = [&] {
    const auto shot = status.createComponentSnapshot(status.getLocalBounds(), true, 1.0f);
    return shot.getPixelAt(shot.getWidth() - 8 * audio::look::kGrid, shot.getHeight() - 2);
  };
  const auto lit = [&] { return half().getSaturation() > 0.3f; };
  EXPECT_TRUE(Until([&] { return load() < 40 && !lit(); }));
  session.Play(juce::MidiMessage::noteOn(1, engine::testing::kFallsBehind, juce::uint8{100}));
  EXPECT_TRUE(Until([&] { return load() > 90; }));
  EXPECT_TRUE(lit());
  EXPECT_EQ(tip(), before);  // Or it would never be still for long enough to show.
}

// As on a drive that is too slow, or was unplugged.
TEST_F(DeskTest, TheBarSaysThatASoundIsNotReadInTime) {
  const auto file = juce::File(::testing::TempDir()).getChildFile("Long.wav");
  engine::testing::WriteLong(file, 60, 48000);
  session.AddSounds({file}, 0, 0);
  const auto fine = [&] { return desk.bar().status().startsWith("CPU "); };
  transport.Play();
  ASSERT_TRUE(Until([&] { return fine() && transport.position() > engine::kTicksPerBeat; }));
  const auto& audio = session.song().tracks.back().clips[0].audio;
  ASSERT_TRUE(project::SoundFile(session.place(), audio->file).deleteFile());
  session.engine().PlaySong(60 * engine::kTicksPerBeat);
  EXPECT_TRUE(Until([&] { return desk.bar().status() == "Can't read audio in time"; }));
  transport.Stop();
  EXPECT_TRUE(Until(fine));
}

TEST_F(DeskTest, TheComputersKeysCanBeSwitchedOff) {
  Install();
  std::vector<bool> said;
  desk.on_types = [&](bool on) { said.push_back(on); };
  dynamic_cast<juce::Button&>(*desk.bar().findChildWithID("computer keyboard")).onClick();
  session.engine().on_keys("a");  // In the window of a plug-in too.
  EXPECT_FALSE(desk.keys().holding());
  session.engine().on_keys(" ");  // Which is no note.
  EXPECT_TRUE(transport.playing());
  desk.SetTypes(true);
  EXPECT_EQ(said, std::vector<bool>{false});
  session.engine().on_keys("a");
  EXPECT_TRUE(desk.keys().holding());
}

// Before the engine starts, which gets it too.
struct HasAKeyboard {
  HasAKeyboard() {
    unlink(pipe.c_str());
    EXPECT_EQ(mkfifo(pipe.c_str(), 0600), 0);
    setenv("KEYBOARD", pipe.c_str(), 1);
    file = open(pipe.c_str(), O_RDWR);
  }
  ~HasAKeyboard() {
    close(file);
    unsetenv("KEYBOARD");
  }
  const std::string pipe = ::testing::TempDir() + "desk_keyboard" + std::to_string(getpid());
  int file = -1;
};
class KeyboardTest : public HasAKeyboard, public DeskTest {};

TEST_F(KeyboardTest, TheLightIsOnWhileAMidiKeyboardSendsSomething) {
  Install();
  const auto& light = *desk.bar().findChildWithID("midi in");
  auto& tip = dynamic_cast<const juce::SettableTooltipClient&>(light);
  EXPECT_TRUE(Until([&] {
    return const_cast<juce::SettableTooltipClient&>(tip).getTooltip() == "MIDI In: Keyboard";
  }));
  EXPECT_FALSE(desk.bar().midi());
  constexpr std::array<unsigned char, 3> kNote{0x90, 60, 100};
  ASSERT_EQ(write(file, kNote.data(), 3), 3);
  audio::testing::Repaints repaints(*desk.bar().findChildWithID("midi in"));
  EXPECT_TRUE(Until([&] { return desk.bar().midi(); }));
  EXPECT_EQ(repaints.count(), 1);
  for (int i = 0; i < 9; ++i) desk.bar().Refresh();  // As each note that is recorded does.
  EXPECT_TRUE(desk.bar().midi());
  EXPECT_TRUE(Until([&] { return !desk.bar().midi(); }));
}

// As above.
struct HasAScreen {
  engine::testing::Screen screen;
};
class WindowTest : public HasAScreen, public DeskTest {};

// As the app does, with what the player chose the last time.
TEST_F(WindowTest, ThemeChosenBeforeItOpensIsInItsFields) {
  Appearance appearance;
  appearance.Choose(Appearance::Choice::kLight);
  desk.addToDesktop(0);
  desk.setVisible(true);
  std::vector<juce::Component*> all{&desk};
  int labels = 0;
  for (size_t i = 0; i < all.size(); ++i) {
    for (auto* const child : all[i]->getChildren()) all.push_back(child);
    if (dynamic_cast<juce::Label*>(all[i]) == nullptr) continue;
    ++labels;
    EXPECT_EQ(all[i]->findColour(juce::Label::textColourId), audio::look::kChalk.ink);
  }
  EXPECT_GT(labels, 0);
  desk.removeFromDesktop();
  appearance.Choose(Appearance::Choice::kDark);
}

TEST_F(WindowTest, AKeyShowsThatTabIsOnIt) {
  audio::look::LookAndFeel look(audio::look::kSlate);
  audio::Key key("a key", "A key", [](auto&, auto) {}, [] {});
  key.setLookAndFeel(&look);
  key.setWantsKeyboardFocus(true);
  key.setSize(80, 24);
  key.addToDesktop(0);
  key.setVisible(true);
  const auto shot = [&] { return key.createComponentSnapshot(key.getLocalBounds(), true, 1.0f); };
  for (const bool on : {false, true}) {
    key.setToggleState(on, juce::dontSendNotification);
    EXPECT_TRUE(Until([&] {
      key.grabKeyboardFocus();
      return key.hasKeyboardFocus(false);
    }));
    const auto with = shot();
    key.giveAwayKeyboardFocus();
    const auto without = shot();
    float most = 1.0f;
    for (int x = 0; x < 5; ++x)
      most = std::max(most,
                      audio::testing::Contrast(with.getPixelAt(x, 12), without.getPixelAt(x, 12)));
    EXPECT_GE(most, 3.0f) << on;
  }
  key.setLookAndFeel(nullptr);
}

TEST_F(WindowTest, OpensTheEditorOfATracksEffect) {
  Install();
  session.SetInstrument(*found[0]);
  ASSERT_TRUE(Until([&] { return Instrument() == "Faulty" && session.playing(); }));
  Choose(EffectsMenu(session, session.shown()), "MuchQ/" + found[2]->name);
  const int id = session.song().tracks[0].effects.at(0).id;
  ASSERT_TRUE(Until([&] { return session.playing(id); }));
  Choose(EffectMenu(session, id), "Open Editor");
  EXPECT_TRUE(Until([&] { return screen.Shows(found[2]->name.toStdString()); }));
}

TEST_F(WindowTest, EachSlotOfAStripOpensItsOwnEditor) {
  Install();
  session.SetInstrument(*found[0]);
  session.AddEffect(1, *found[2]);
  ASSERT_TRUE(Until([&] { return !session.song().tracks[0].effects.empty(); }));
  const int id = session.song().tracks[0].effects[0].id;
  ASSERT_TRUE(Until([&] { return session.playing(1) && session.playing(id); }));
  desk.arrangement().Show(Layout::kMixer);
  auto* const strip = desk.arrangement().mixer().findChildWithID("strip 1");
  const auto click = [](juce::Component* slot) {
    dynamic_cast<Device&>(*slot).clicked(juce::ModifierKeys::leftButtonModifier);
  };
  click(strip->findChildWithID("effects")->findChildWithID("effect " + juce::String(id)));
  EXPECT_TRUE(Until([&] { return screen.Shows(found[2]->name.toStdString()); }));
  EXPECT_FALSE(screen.Shows("Faulty"));
  click(strip->findChildWithID("instrument"));
  EXPECT_TRUE(Until([&] { return screen.Shows("Faulty"); }));
}

TEST_F(WindowTest, AClickOnADeviceOpensItsEditor) {
  Install();
  session.SetInstrument(*found[0]);
  ASSERT_TRUE(Until([&] { return Instrument() == "Faulty" && session.playing(); }));
  bool menu = false;
  desk.arrangement().heads().show = [&](auto, auto*) { menu = true; };
  auto& key = Slot("instrument");
  key.clicked(juce::ModifierKeys::leftButtonModifier);
  EXPECT_TRUE(Until([&] { return screen.Shows("Faulty"); }));
  EXPECT_FALSE(menu);
  key.clicked(juce::ModifierKeys::rightButtonModifier);
  EXPECT_TRUE(menu);
  menu = false;
  const auto press = [&](int x) {
    const auto now = juce::Time::getCurrentTime();
    const juce::Point at(static_cast<float>(x), 9.0f);
    juce::Component& on = key;
    on.mouseDown({juce::Desktop::getInstance().getMainMouseSource(), at,
                  juce::ModifierKeys::leftButtonModifier, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &key, &key,
                  now, at, now, 1, false});
    key.clicked(juce::ModifierKeys::leftButtonModifier);
    return std::exchange(menu, false);
  };
  EXPECT_FALSE(press(key.getWidth() / 2));
  EXPECT_TRUE(press(key.getWidth() - 4));  // On its arrow.
}

// As the player turns its knobs, and has to hear what they do.
TEST_F(DeskTest, KeysInTheWindowOfAPluginPlayIt) {
  Install();
  session.engine().on_keys("a");
  EXPECT_TRUE(desk.keys().holding());
  EXPECT_TRUE(Until([&] { return Level(desk) > 0.1f; }));
  session.engine().on_keys("a");
  EXPECT_TRUE(desk.keys().holding());
  session.engine().on_keys("");
  EXPECT_FALSE(desk.keys().holding());
  EXPECT_TRUE(Until([&] { return Level(desk) < 0.01f; }));
}

// On Linux, JUCE never hears that a key came up once another window has the focus.
TEST_F(DeskTest, AKeyThatTheDeskStillTakesForHeldIsNotHeldThere) {
  Install();
  desk.keys().is_down = [](const juce::KeyPress& key) { return key.getKeyCode() == 'a'; };
  desk.keys().keyStateChanged(true, nullptr);
  desk.keys().LetGo();
  session.engine().on_keys("a");
  EXPECT_TRUE(desk.keys().holding());
  session.engine().on_keys("");
  EXPECT_FALSE(desk.keys().holding());
  desk.keys().keyStateChanged(true, nullptr);  // Here it is another matter.
  EXPECT_TRUE(desk.keys().holding());
}

TEST_F(DeskTest, ANoteFromThereEndsThoughTheDeskAsksSomething) {
  Install();
  session.engine().on_keys("a");
  ASSERT_TRUE(desk.keys().holding());
  desk.enterModalState();
  session.engine().on_keys("");
  EXPECT_FALSE(desk.keys().holding());
  desk.exitModalState(0);
}

TEST_F(DeskTest, KeysThereDoNothingWhileTheDeskAsksSomething) {
  Install();
  desk.enterModalState();
  session.engine().on_keys(" a");
  EXPECT_FALSE(desk.keys().holding());
  EXPECT_FALSE(transport.playing());
  desk.exitModalState(0);
}

TEST_F(DeskTest, TheSpaceBarIsAShortcutThereToo) {
  session.engine().on_keys(" ");
  EXPECT_TRUE(transport.playing());
  session.engine().on_keys(" a");  // It is still held.
  EXPECT_TRUE(transport.playing());
  session.engine().on_keys("");
  session.engine().on_keys(" ");
  EXPECT_FALSE(transport.playing());
}

TEST_F(DeskTest, TheLoadOpensTheSettings) {
  int opened = 0;
  desk.on_settings = [&] { ++opened; };
  Install();
  ASSERT_TRUE(Until([&] { return desk.bar().status().startsWith("CPU"); }));
  dynamic_cast<juce::Button&>(*desk.bar().findChildWithID("status")).onClick();
  EXPECT_EQ(opened, 1);
}

// A menu gets the rest of the keys, so the desk would never hear that this one came up.
TEST_F(DeskTest, LetsGoOfTypedNotesUnderAMenu) {
  Install();
  bool down = true;
  desk.keys().is_down = [&](const juce::KeyPress& key) { return down && key.getKeyCode() == 'a'; };
  desk.keys().keyStateChanged(true, nullptr);
  desk.Tick();
  EXPECT_TRUE(desk.keys().holding());
  juce::Component menu;
  menu.enterModalState(false);
  desk.Tick();
  EXPECT_FALSE(desk.keys().holding());
  menu.exitModalState(0);
}

TEST_F(DeskTest, CountsInAndThenShowsWhereTheSongIs) {
  Install();
  const auto& bar = dynamic_cast<Bar&>(*desk.findChildWithID("bar"));
  const auto& line = *desk.arrangement().findChildWithID("line");
  transport.Record();
  EXPECT_TRUE(Until([&] { return bar.place().startsWith("-"); }));
  EXPECT_TRUE(Until([&] { return bar.place() == "1.2"; }));
  EXPECT_GT(line.getX(), desk.arrangement().XOf(0));
}

}  // namespace
}  // namespace studio
