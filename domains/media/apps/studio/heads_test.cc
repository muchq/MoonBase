#include "domains/media/apps/studio/heads.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <cmath>
#include <stdexcept>
#include <vector>

#include "domains/media/apps/studio/slots.h"
#include "domains/media/libs/audio/testing/repaints.h"

namespace studio {
namespace {

std::vector<juce::String> Texts(const juce::PopupMenu& menu) {
  std::vector<juce::String> texts;
  for (juce::PopupMenu::MenuItemIterator each(menu, true); each.next();)
    if (!each.getItem().isSeparator && !each.getItem().isSectionHeader)
      texts.push_back(each.getItem().text);
  return texts;
}
void Pick(const juce::PopupMenu& menu, const juce::String& text) {
  for (juce::PopupMenu::MenuItemIterator each(menu, true); each.next();)
    if (each.getItem().text == text) return each.getItem().action();
  FAIL() << text;
}

class HeadsTest : public ::testing::Test {
 protected:
  HeadsTest() {
    heads.setLookAndFeel(&look);
    session.on_change = rows.on_change = [this] { heads.Refresh(); };
    heads.setSize(Heads::kWidth, 4 * Heads::kRow);
    session.Edit("two tracks", [](auto& song) {
      song.tracks.push_back({.name = "Bass", .instrument = {}, .id = 7});
    });
    session.Select(1);
  }
  ~HeadsTest() override {
    session.on_change = [] {};
  }

  template <typename Part>
  Part& Of(int track, const char* id) {
    auto* const head = heads.findChildWithID("track " + juce::String(track));
    auto* const part = head ? dynamic_cast<Part*>(head->findChildWithID(id)) : nullptr;
    if (part == nullptr) throw std::runtime_error(id);
    return *part;
  }
  juce::Slider& Slider(int track, const char* id) { return Of<juce::Slider>(track, id); }
  void Click(int track, const char* id) { Of<juce::Button>(track, id).onClick(); }
  // As the mouse would, in the middle of it.
  static void Click(juce::Button& on, int button = juce::ModifierKeys::leftButtonModifier) {
    dynamic_cast<Device&>(on).clicked(juce::ModifierKeys(button));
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
  void ClickAt(int y) { heads.mouseDown(Event(heads, {20, y}, {20, y})); }
  const engine::Mix& Mix(size_t row) const { return session.song().tracks[row].mix; }

  const juce::ScopedJuceInitialiser_GUI juce_;
  Session session{juce::File("/nonexistent/engine"),
                  juce::File(::testing::TempDir()).getChildFile("Untitled.mqstudio")};
  audio::look::LookAndFeel look{audio::look::kRust};
  Rows rows;
  Heads heads{session, rows};
};

// It isn't heard, so there is nothing to mix.
TEST_F(HeadsTest, ATrackThatMovesOthersHasNoFaders) {
  const auto shows = [&](int track) {
    int shown = 0;
    for (const char* const id : {"mute", "solo", "volume", "pan"})
      shown += Of<juce::Component>(track, id).isVisible();
    return shown;
  };
  EXPECT_EQ(shows(7), 4);
  session.Select(7);
  session.SetMover(true);
  EXPECT_EQ(shows(7), 0);
  const auto& head = *Of<juce::Component>(7, "automation").getParentComponent();
  EXPECT_EQ(head.getDescription(), "Modulator");
  EXPECT_TRUE(Of<juce::Component>(7, "automation").isVisible());
  EXPECT_EQ(shows(1), 4);
  session.Undo();
  EXPECT_EQ(shows(7), 4);
  EXPECT_EQ(head.getDescription(), "");
}

TEST_F(HeadsTest, AClickChoosesATrackOrAddsOne) {
  ClickAt(Heads::kRow + 5);
  EXPECT_EQ(session.track(), 7);
  ClickAt(5);
  EXPECT_EQ(session.track(), 1);
  EXPECT_EQ(session.undoes(), "two tracks");  // Which is no edit.
  ClickAt(2 * Heads::kRow + 5);               // The mix is no track.
  EXPECT_EQ(session.track(), 1);
  EXPECT_EQ(session.song().tracks.size(), 2u);
  ClickAt(3 * Heads::kRow + 5);
  ASSERT_EQ(session.song().tracks.size(), 3u);
  EXPECT_EQ(session.track(), session.song().tracks[2].id);
  ClickAt(5 * Heads::kRow + 5);  // Under where one is added.
  EXPECT_EQ(session.song().tracks.size(), 3u);
}

TEST_F(HeadsTest, TheMixIsUnderTheTracksAndHasFadersToo) {
  auto* const head = heads.findChildWithID("mix");
  ASSERT_NE(head, nullptr);
  EXPECT_EQ(head->getY(), 2 * Heads::kRow);
  EXPECT_EQ(head->getTitle(), "Main");
  const auto part = [&](const char* id) { return head->findChildWithID(id); };
  EXPECT_FALSE(part("mute")->isVisible() || part("solo")->isVisible());
  for (const char* const id : {"volume", "pan"}) {
    auto& slider = dynamic_cast<juce::Slider&>(*part(id));
    EXPECT_TRUE(slider.isVisible());
    const juce::Point from{slider.getWidth() / 2, 5}, to = from.translated(-12, 0);
    slider.mouseDown(Event(slider, from, from));
    slider.mouseDrag(Event(slider, to, from));
    slider.mouseUp(Event(slider, to, from));
  }
  EXPECT_LT(session.song().mix.volume, 0.0);
  EXPECT_LT(session.song().mix.pan, 0.0);
  EXPECT_EQ(Mix(0), engine::Mix());
  session.Undo();
  session.Undo();
  EXPECT_EQ(session.song().mix, engine::Mix());
  dynamic_cast<juce::Button&>(*part("automation")).onClick();
  EXPECT_TRUE(rows.open(engine::kMix));
  EXPECT_EQ(head->getHeight(), 2 * Heads::kRow);
}

// And the keys still play the last one, which is lit less.
TEST_F(HeadsTest, AClickOnTheMainTrackChoosesIt) {
  heads.Refresh();
  const auto lit = [&](const char* id) {
    auto& head = *heads.findChildWithID(id);
    return head.createComponentSnapshot({4, 0, 1, 4}, false, 1.0f).getPixelAt(0, 1).getBrightness();
  };
  const float chosen = lit("track 1"), other = lit("mix");
  ASSERT_GT(chosen, other);
  ClickAt(2 * Heads::kRow + 5);
  heads.Refresh();
  EXPECT_EQ(session.shown(), engine::kMix);
  EXPECT_GT(lit("track 1"), other);
  EXPECT_LT(lit("track 1"), chosen);
  EXPECT_EQ(lit("mix"), chosen);
}

TEST_F(HeadsTest, AClickIsOnWhatHasBeenScrolledThere) {
  heads.Scroll(Heads::kRow);
  ClickAt(5);
  EXPECT_EQ(session.track(), 7);
  EXPECT_EQ(heads.findChildWithID("track 7")->getY(), 0);
}

TEST_F(HeadsTest, ADragIsOneEditOnceItEnds) {
  for (const char* const id : {"volume", "pan"}) {
    SCOPED_TRACE(id);
    auto& slider = Slider(7, id);
    const auto before = Mix(1);
    const juce::Point from{slider.getWidth() / 2, 5};
    slider.mouseDown(Event(slider, from, from));
    EXPECT_EQ(Mix(1), before);  // It doesn't jump to the mouse.
    const double start = slider.getValue();
    for (const int x : {-4, -8, -12}) {
      slider.mouseDrag(Event(slider, from.translated(x, 0), from));
      heads.Refresh();  // As anything may change meanwhile.
    }
    // The thumb stays under the mouse.
    EXPECT_NEAR(slider.getPositionOfValue(start) - slider.getPositionOfValue(slider.getValue()), 12,
                1);
    EXPECT_EQ(Mix(1), before);
    slider.mouseUp(Event(slider, from.translated(-12, 0), from));
    EXPECT_EQ(juce::String(id) == "pan" ? Mix(1).pan : Mix(1).volume, slider.getValue());
    EXPECT_EQ(Mix(0), engine::Mix());
    session.Undo();
    EXPECT_EQ(Mix(1), before);
    EXPECT_EQ(slider.getValue(), start);
    EXPECT_EQ(session.undoes(), "two tracks");
  }
}

// The last digits are lost in the file, and then the fader rounds what is left.
TEST_F(HeadsTest, APressThatMovesNothingIsNoEdit) {
  session.Edit("mixing", [](auto& song) {
    song.tracks[1].mix = {std::nextafter(-3.9, 0.0), std::nextafter(0.3, 1.0)};
  });
  for (const char* const id : {"volume", "pan"}) {
    auto& slider = Slider(7, id);
    slider.mouseDown(Event(slider, {20, 5}, {20, 5}));
    slider.mouseUp(Event(slider, {20, 5}, {20, 5}));
    EXPECT_EQ(session.undoes(), "mixing") << id;
  }
}

TEST_F(HeadsTest, TheWheelIsForTheTracks) {
  auto& slider = Slider(7, "volume");
  slider.mouseWheelMove(Event(slider, {20, 5}, {20, 5}, 0, 0), {0.0f, 1.0f, false, false, false});
  EXPECT_EQ(slider.getValue(), 0.0);
  EXPECT_EQ(session.undoes(), "two tracks");
}

TEST_F(HeadsTest, ANameIsNoControl) {
  heads.setVisible(true);
  EXPECT_EQ(heads.getComponentAt(20, 5), &heads);
  auto& mute = Of<juce::Button>(7, "mute");
  EXPECT_EQ(heads.getComponentAt(heads.getLocalPoint(&mute, mute.getLocalBounds().getCentre())),
            &mute);
}

TEST_F(HeadsTest, AScreenReaderSaysWhichTrackTheyAreOf) {
  auto& head = *heads.findChildWithID("track 7");
  EXPECT_EQ(head.getTitle(), "Bass");
  EXPECT_TRUE(head.isFocusContainer());
  const auto handler = head.createAccessibilityHandler();
  EXPECT_EQ(handler->getRole(), juce::AccessibilityRole::group);
  session.Edit("naming", [](auto& song) { song.tracks[1].name = "Lead"; });
  EXPECT_EQ(head.getTitle(), "Lead");
}

TEST_F(HeadsTest, NamesThePluginThatHasTrouble) {
  juce::PluginDescription gone;
  gone.name = "Gone";
  session.SetInstalled({});
  session.Edit("an effect", [&](auto& song) {
    song.tracks[1].effects.push_back({99, project::Describe(gone)});
  });
  EXPECT_EQ(session.Trouble(7), 99);
  session.Edit("an instrument",
               [&](auto& song) { song.tracks[1].instrument = project::Describe(gone); });
  EXPECT_EQ(session.Trouble(7), 7);
  EXPECT_EQ(session.Trouble(1), std::nullopt);
  EXPECT_EQ(session.Trouble(engine::kMix), std::nullopt);
  session.Edit("an effect of the mix",
               [&](auto& song) { song.effects = {{98, project::Describe(gone)}}; });
  EXPECT_EQ(session.Trouble(engine::kMix), 98);
  session.Edit("off", [&](auto& song) { song.effects[0].on = false; });
  EXPECT_EQ(session.Trouble(engine::kMix), std::nullopt);
}

TEST_F(HeadsTest, ALaneOpensUnderItsTrack) {
  auto& automation = Of<juce::Button>(1, "automation");
  EXPECT_FALSE(Of<juce::Button>(1, "lane").isVisible());
  Click(1, "automation");
  EXPECT_TRUE(rows.open(1));
  EXPECT_TRUE(automation.getToggleState());
  EXPECT_TRUE(Of<juce::Button>(1, "lane").isVisible());
  EXPECT_EQ(heads.findChildWithID("track 1")->getHeight(), 2 * Heads::kRow);
  EXPECT_EQ(heads.findChildWithID("track 7")->getY(), 2 * Heads::kRow);
  ClickAt(2 * Heads::kRow + 5);
  EXPECT_EQ(session.track(), 7);
  ClickAt(Heads::kRow + 5);
  EXPECT_EQ(session.track(), 1);
  ClickAt(4 * Heads::kRow + 5);
  EXPECT_EQ(session.song().tracks.size(), 3u);
  Click(1, "automation");
  EXPECT_FALSE(rows.open(1));
  EXPECT_FALSE(automation.getToggleState());
  EXPECT_EQ(heads.findChildWithID("track 7")->getY(), Heads::kRow);
}

TEST_F(HeadsTest, SaysWhatTheLaneShows) {
  rows.Open(session.song(), 7);
  EXPECT_EQ(Of<juce::Button>(7, "lane").getTitle(), "Automation: Volume");
  rows.Open(session.song(), 7, {Target::Kind::kPan});
  EXPECT_EQ(Of<juce::Button>(7, "lane").getTitle(), "Automation: Pan");
}

TEST_F(HeadsTest, AFaderFollowsItsCurveAndCannotBeMoved) {
  session.Edit("curves", [](auto& song) {
    song.tracks[1].mix.volume = -3.0;
    song.tracks[1].curves.volume = {{0, -30.0f}, {0, -20.0f}, {960, 0.0f}};
  });
  auto& volume = Slider(7, "volume");
  heads.Tick(true);
  EXPECT_NEAR(volume.getValue(), -20.0, 0.05);
  EXPECT_FALSE(volume.isEnabled());
  EXPECT_TRUE(Slider(7, "pan").isEnabled());
  EXPECT_TRUE(Slider(1, "volume").isEnabled());
  session.Edit("no curves", [](auto& song) { song.tracks[1].curves = {}; });
  EXPECT_TRUE(volume.isEnabled());
  EXPECT_NEAR(volume.getValue(), -3.0, 0.05);
}

TEST_F(HeadsTest, NothingElseMovesAFaderThatHasACurve) {
  session.Edit("a curve", [](auto& song) { song.tracks[1].curves.volume = {{0, -30.0f}}; });
  auto& volume = Slider(7, "volume");
  {
    const juce::Slider::ScopedDragNotification drag(volume);  // As a screen reader does.
    volume.setValue(-12.0, juce::sendNotificationSync);
  }
  EXPECT_EQ(Mix(1), engine::Mix());
  EXPECT_EQ(session.undoes(), "a curve");
}

TEST_F(HeadsTest, ACurveThatComesDuringADragEndsIt) {
  auto& volume = Slider(7, "volume");
  volume.mouseDown(Event(volume, {50, 5}, {50, 5}));
  volume.mouseDrag(Event(volume, {30, 5}, {50, 5}));
  session.Edit("a curve", [](auto& song) { song.tracks[1].curves.volume = {{0, -30.0f}}; });
  volume.mouseUp(Event(volume, {30, 5}, {50, 5}));
  EXPECT_EQ(Mix(1), engine::Mix());
  EXPECT_EQ(session.undoes(), "a curve");
}

TEST_F(HeadsTest, ADoubleClickPutsItBack) {
  session.Edit("mixing", [](auto& song) { song.tracks[1].mix = {-20.0, 0.5, true}; });
  for (const char* const id : {"volume", "pan"}) {
    auto& slider = Slider(7, id);
    slider.mouseDoubleClick(Event(slider, {5, 5}, {5, 5}, 2));
  }
  EXPECT_EQ(Mix(1), (engine::Mix{0.0, 0.0, true}));
  session.Undo();
  EXPECT_EQ(Mix(1), (engine::Mix{0.0, 0.5, true}));
}

TEST_F(HeadsTest, SaysWhatTheyAreSetTo) {
  EXPECT_EQ(Slider(1, "volume").getTextFromValue(-3.28), "-3.3 dB");
  EXPECT_EQ(Slider(1, "volume").getTextFromValue(6.0), "+6.0 dB");
  EXPECT_EQ(Slider(1, "volume").getTextFromValue(engine::Mix::kQuietest), "-inf dB");
  EXPECT_EQ(Slider(1, "pan").getTextFromValue(0.0), "Center");
  EXPECT_EQ(Slider(1, "pan").getTextFromValue(-0.3), "30L");
  EXPECT_EQ(Slider(1, "pan").getTextFromValue(1.0), "100R");
  EXPECT_EQ(Slider(1, "volume").getTitle(), "Volume");
}

TEST_F(HeadsTest, MutingIsAnEditAndSoloingIsNot) {
  Click(7, "mute");
  EXPECT_TRUE(Mix(1).mute);
  EXPECT_FALSE(Mix(0).mute);
  EXPECT_TRUE(Of<juce::Button>(7, "mute").getToggleState());
  EXPECT_EQ(session.undoes(), "Mute Bass");
  Click(7, "mute");
  EXPECT_FALSE(Mix(1).mute);
  EXPECT_EQ(session.undoes(), "Unmute Bass");
  Click(7, "solo");
  EXPECT_TRUE(session.soloed(7));
  EXPECT_TRUE(Of<juce::Button>(7, "solo").getToggleState());
  EXPECT_FALSE(Of<juce::Button>(1, "solo").getToggleState());
  Click(7, "solo");
  EXPECT_FALSE(session.soloed(7));
  EXPECT_EQ(session.undoes(), "Unmute Bass");
}

TEST_F(HeadsTest, ABusHasAHeadLikeATrack) {
  session.AddBus();
  const int bus = session.track();
  Click(bus, "mute");
  EXPECT_TRUE(Mix(2).mute);
  Slider(bus, "volume").setValue(-6.0);
  session.StopTrying();
  ClickAt(5);
  EXPECT_EQ(session.track(), 1);
  ClickAt(2 * Heads::kRow + 5);
  EXPECT_EQ(session.track(), bus);
}

TEST_F(HeadsTest, EachHeadGoesWithItsTrack) {
  auto& bass = Slider(7, "volume");
  session.Edit("deleting", [](auto& song) { song.tracks.erase(song.tracks.begin()); });
  EXPECT_EQ(heads.findChildWithID("track 1"), nullptr);
  EXPECT_EQ(heads.findChildWithID("track 7")->getY(), 0);
  EXPECT_EQ(&Slider(7, "volume"), &bass);
  {
    const juce::Slider::ScopedDragNotification drag(bass);  // As a screen reader does.
    bass.setValue(-12.0, juce::sendNotificationSync);
  }
  EXPECT_EQ(Mix(0).volume, -12.0);
}

// Each note that is recorded changes the song.
TEST_F(HeadsTest, IsNotDrawnAgainForWhatItDoesNotShow) {
  audio::testing::Repaints repaints(*heads.findChildWithID("track 7"));
  session.Edit("slower", [](auto& song) { song.tempo = {{0, 100}}; });
  EXPECT_EQ(repaints.count(), 0);
  session.Edit("naming", [](auto& song) { song.tracks[1].name = "Lead"; });
  EXPECT_EQ(repaints.count(), 1);
  session.Solo(1, true);  // Which silences it.
  EXPECT_EQ(repaints.count(), 2);
}

TEST_F(HeadsTest, HasRoomForAllOfIt) {
  rows.Open(session.song(), 7);
  const auto* const head = heads.findChildWithID("track 7");
  EXPECT_EQ(head->getBounds(), juce::Rectangle(0, Heads::kRow, Heads::kWidth, 2 * Heads::kRow));
  for (const auto* const each : head->getChildren()) {
    EXPECT_GE(each->getWidth(), 2 * audio::look::kGrid) << each->getComponentID();
    EXPECT_GE(each->getHeight(), 2 * audio::look::kGrid) << each->getComponentID();
    EXPECT_TRUE(head->getLocalBounds().contains(each->getBounds())) << each->getComponentID();
    EXPECT_FALSE(each->getWantsKeyboardFocus()) << each->getComponentID();  // As keys play notes.
    for (const auto* const other : head->getChildren())
      EXPECT_TRUE(other == each || !other->isVisible() || !each->isVisible() ||
                  !other->getBounds().intersects(each->getBounds()));
  }
}

TEST_F(HeadsTest, AnInstrumentIsChosenOnItsTrack) {
  session.SetInstalled({Plugin("Moono", true), Plugin("Magpie", true), Plugin("Toasty", false)});
  juce::PopupMenu menu;
  juce::Component* beside = nullptr;
  bool chose = false;
  heads.on_choose = [&] { chose = true; };
  heads.show = [&](juce::PopupMenu shown, juce::Component* from) {
    menu = std::move(shown);
    beside = from;
  };
  auto& slot = Of<juce::Button>(7, "instrument");
  EXPECT_EQ(slot.getTitle(), "+ Instrument");
  Click(slot);
  EXPECT_TRUE(chose);
  EXPECT_EQ(session.track(), 7);
  EXPECT_EQ(beside, &slot);
  EXPECT_EQ(Texts(menu), (std::vector<juce::String>{"Magpie", "Moono"}));
  session.Select(1);  // While that is open.
  Pick(menu, "Moono");
  EXPECT_EQ(slot.getTitle(), "Moono");
  EXPECT_EQ(Of<juce::Button>(1, "instrument").getTitle(), "+ Instrument");
  EXPECT_EQ(session.track(), 7);
  Click(slot, juce::ModifierKeys::rightButtonModifier);
  Pick(menu, "Magpie");
  EXPECT_EQ(slot.getTitle(), "Magpie");
  EXPECT_EQ(session.song().tracks.size(), 2u);

  Click(Of<juce::Button>(7, "instrument"), juce::ModifierKeys::rightButtonModifier);
  session.Select(7);
  session.DeleteTrack();
  const auto before = session.song();
  Pick(menu, "Moono");  // Which was for the one that has gone.
  EXPECT_EQ(session.song(), before);
}

TEST_F(HeadsTest, ANewTrackAsksForItsInstrument) {
  std::vector<juce::Component*> beside;
  heads.show = [&](const juce::PopupMenu&, juce::Component* from) { beside.push_back(from); };
  ClickAt(3 * Heads::kRow + 5);
  EXPECT_TRUE(beside.empty());  // As there is none to choose.
  session.SetInstalled({Plugin("Moono", true)});
  ClickAt(4 * Heads::kRow + 5);
  ASSERT_EQ(beside.size(), 1u);
  EXPECT_EQ(beside[0], &Of<juce::Component>(session.track(), "instrument"));
  session.AddTrack();  // By a shortcut, as the keys may go on to do more.
  EXPECT_EQ(beside.size(), 1u);
}

TEST_F(HeadsTest, OnlyATrackThatPlaysHasAnInstrument) {
  session.AddBus();
  EXPECT_FALSE(Of<juce::Component>(session.track(), "instrument").isVisible());
  EXPECT_FALSE(heads.findChildWithID("mix")->findChildWithID("instrument")->isVisible());
  EXPECT_TRUE(Of<juce::Component>(7, "instrument").isVisible());
}

TEST_F(HeadsTest, ItsEffectsAreBesideItsInstrument) {
  session.SetInstalled({Plugin("Moono", true), Plugin("Toasty", false)});
  juce::PopupMenu menu;
  heads.show = [&](juce::PopupMenu shown, juce::Component*) { menu = std::move(shown); };
  auto& slot = Of<juce::Button>(7, "effects");
  EXPECT_EQ(slot.getTitle(), "+ FX");
  Click(slot);
  EXPECT_EQ(session.track(), 7);
  Pick(menu, "Toasty");
  EXPECT_EQ(slot.getTitle(), "FX 1");
  EXPECT_TRUE(slot.getToggleState());
  EXPECT_EQ(slot.getTooltip(), "Toasty");
  session.Edit("an effect", [](auto& song) {
    song.tracks[1].effects.push_back({99, project::Describe(Plugin("Gone", false))});
  });
  EXPECT_EQ(slot.getTitle(), "FX 2, error");
  EXPECT_EQ(slot.getTooltip(), "Toasty, Gone (error)");
  EXPECT_EQ(Of<juce::Button>(7, "instrument").getTitle(), "+ Instrument");
  for (const int id : {session.song().tracks[1].effects[0].id, 99}) session.TurnEffect(id, false);
  EXPECT_EQ(slot.getTitle(), "FX 2");
  EXPECT_FALSE(slot.getToggleState());
  auto& mix =
      dynamic_cast<juce::Button&>(*heads.findChildWithID("mix")->findChildWithID("effects"));
  Click(mix);
  Pick(menu, "Toasty");
  EXPECT_EQ(session.song().effects.size(), 1u);
  EXPECT_EQ(mix.getTitle(), "FX 1");
}

TEST_F(HeadsTest, ATrackThatMovesOthersSaysWhatWhereItsFadersWouldBe) {
  EXPECT_FALSE(Of<juce::Component>(7, "targets").isVisible());
  session.Select(7);
  session.SetMover(true);
  auto& targets = Of<juce::Button>(7, "targets");
  EXPECT_TRUE(targets.isVisible());
  EXPECT_EQ(targets.getTitle(), "No targets");
  EXPECT_FALSE(Of<juce::Component>(7, "effects").isVisible());
  juce::PopupMenu menu;
  heads.show = [&](juce::PopupMenu shown, juce::Component*) { menu = std::move(shown); };
  Click(targets);
  Pick(menu, "Use as Instrument");
  EXPECT_FALSE(targets.isVisible());
}

TEST_F(HeadsTest, ItsMenuIsAboutThatTrackAndNotTheChosenOne) {
  Pick(heads.MenuOf(7), "Group into New Bus");
  ASSERT_EQ(session.song().tracks.size(), 3u);
  EXPECT_TRUE(session.song().tracks[2].bus);
  EXPECT_EQ(session.song().tracks[1].out, session.song().tracks[2].id);
  EXPECT_EQ(session.song().tracks[0].out, 0);
  session.Select(1);
  Pick(heads.MenuOf(7), "Delete Track");
  EXPECT_EQ(project::Find(session.song(), 7), nullptr);
  EXPECT_NE(project::Find(session.song(), 1), nullptr);
}

// As the group goes where the track went.
TEST_F(HeadsTest, AGroupOfWhatIsInOneIsInThatToo) {
  Pick(heads.MenuOf(7), "Group into New Bus");
  const int outer = session.song().tracks[1].out;
  Pick(heads.MenuOf(7), "Group into New Bus");
  const int inner = session.song().tracks[1].out;
  ASSERT_NE(inner, outer);
  EXPECT_EQ(project::Find(session.song(), inner)->out, outer);
}

TEST_F(HeadsTest, ATrackThatMovesOthersIsInNoGroup) {
  session.Select(7);
  session.SetMover(true);
  for (const auto& text : Texts(heads.MenuOf(7))) EXPECT_NE(text, "Group into New Bus");
}

TEST_F(HeadsTest, ADoubleClickOnANameTypesAnother) {
  auto& name = Of<juce::Label>(7, "name");
  EXPECT_EQ(name.getText(), "Bass");
  heads.mouseDoubleClick(Event(heads, {20, Heads::kRow + 5}, {20, Heads::kRow + 5}, 2));
  ASSERT_NE(name.getCurrentTextEditor(), nullptr);
  heads.Refresh();  // As each note that is recorded does.
  ASSERT_NE(name.getCurrentTextEditor(), nullptr);
  name.getCurrentTextEditor()->setText("Lead");
  name.hideEditor(false);
  EXPECT_FALSE(name.isVisible());  // Or it would have the next clicks.
  EXPECT_EQ(session.song().tracks[1].name, "Lead");
  EXPECT_EQ(session.undoes(), "Rename Track");
  Pick(heads.MenuOf(7), "Rename...");
  ASSERT_NE(name.getCurrentTextEditor(), nullptr);
  name.getCurrentTextEditor()->setText(" ");
  name.hideEditor(false);
  EXPECT_EQ(name.getText(), "Lead");
}

TEST_F(HeadsTest, NothingElseIsNamedByADoubleClick) {
  const auto click = [&](juce::Point<int> at) { heads.mouseDoubleClick(Event(heads, at, at, 2)); };
  click({20, Heads::kRow + 30});     // Its instrument.
  click({20, 2 * Heads::kRow + 5});  // The mix.
  click({20, 3 * Heads::kRow + 5});
  EXPECT_EQ(Of<juce::Label>(7, "name").getCurrentTextEditor(), nullptr);
  EXPECT_EQ(Of<juce::Label>(1, "name").getCurrentTextEditor(), nullptr);
  session.Select(7);
  heads.Rename(99);
}

TEST_F(HeadsTest, WhatHasOnlyALetterSaysMoreUnderTheMouse) {
  EXPECT_EQ(Of<juce::Button>(7, "automation").getTooltip(), "Automation");
  EXPECT_EQ(Of<juce::Button>(7, "mute").getTooltip(), "Mute");
  EXPECT_EQ(Of<juce::Button>(7, "solo").getTooltip(), "Solo");
  EXPECT_EQ(Slider(7, "volume").getTooltip(), "Volume");
  EXPECT_EQ(Slider(7, "pan").getTooltip(), "Pan");
}

TEST_F(HeadsTest, ARightClickAnywhereOnATrackOpensItsMenu) {
  std::vector<size_t> opened;
  heads.show = [&](const juce::PopupMenu& menu, juce::Component*) {
    opened.push_back(Texts(menu).size());
  };
  const auto before = session.song();
  const auto click = [&](juce::Component& on, juce::Point<int> at) {
    const auto event = Event(on, at, at, 1, juce::ModifierKeys::rightButtonModifier);
    on.mouseDown(event);
    on.mouseDrag(event);
    on.mouseUp(event);
  };
  click(heads, {20, Heads::kRow + 5});
  EXPECT_EQ(session.track(), 7);
  session.Select(1);
  for (const char* const id : {"automation", "mute", "solo", "volume", "pan"}) {
    auto& on = Of<juce::Component>(7, id);
    click(on, on.getLocalBounds().getBottomRight() - juce::Point(1, 1));
    EXPECT_EQ(session.track(), 7) << id;
    session.Select(1);
  }
  click(heads, {20, 2 * Heads::kRow + 5});  // The mix.
  click(heads, {20, 3 * Heads::kRow + 5});  // Under them all.
  EXPECT_EQ(opened, (std::vector<size_t>{9, 9, 9, 9, 9, 9, 2, 2}));
  EXPECT_EQ(session.song(), before);
  EXPECT_EQ(rows.HeightOf(7), Heads::kRow);
  heads.mouseDoubleClick(
      Event(heads, {20, 5}, {20, 5}, 2, juce::ModifierKeys::rightButtonModifier));
  EXPECT_FALSE(Of<juce::Label>(1, "name").isBeingEdited());
}

}  // namespace
}  // namespace studio
