#include "domains/media/apps/studio/bar.h"

#include <gtest/gtest.h>

#include <algorithm>

#include "domains/media/libs/audio/testing/contrast.h"

namespace studio {
namespace {

using engine::Meter;
using engine::Tempo;

constexpr engine::Tick kBeat = engine::kTicksPerBeat, kBar = 4 * kBeat;

class BarTest : public ::testing::Test {
 protected:
  BarTest() {
    bar.setLookAndFeel(&look);
    bar.setSize(120 * audio::look::kGrid, 5 * audio::look::kGrid);
    session.on_change = transport.on_change = [this] { bar.Refresh(); };
    bar.Refresh();
  }
  ~BarTest() override {
    session.on_change = [] {};
    bar.setLookAndFeel(nullptr);
  }

  audio::Key& KeyOf(const char* id) {
    auto* const key = dynamic_cast<audio::Key*>(bar.findChildWithID(id));
    EXPECT_NE(key, nullptr) << id;
    return *key;
  }
  void Click(const char* id) { KeyOf(id).onClick(); }
  bool IsLit(const char* id) { return KeyOf(id).getToggleState(); }
  juce::Label& FieldOf(const char* id) {
    auto* const field = dynamic_cast<juce::Label*>(bar.findChildWithID(id));
    EXPECT_NE(field, nullptr) << id;
    return *field;
  }
  void TypeIn(const char* id, const juce::String& text) {
    FieldOf(id).setText(text, juce::sendNotificationSync);
  }

  const juce::ScopedJuceInitialiser_GUI juce_;
  Session session{juce::File("/nonexistent/engine"),
                  juce::File(::testing::TempDir()).getChildFile("Untitled.mqstudio")};
  Transport transport{session};
  audio::look::LookAndFeel look{audio::look::kSlate};
  Bar bar{session, transport};
};

juce::MouseEvent Event(juce::Component& on, int y, int from, int modifiers = 0) {
  const auto now = juce::Time::getCurrentTime();
  return {juce::Desktop::getInstance().getMainMouseSource(),
          juce::Point(20, y).toFloat(),
          juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier | modifiers),
          0.0f,
          0.0f,
          0.0f,
          0.0f,
          0.0f,
          &on,
          &on,
          now,
          juce::Point(20, from).toFloat(),
          now,
          1,
          y != from};
}

TEST_F(BarTest, TheTransportIsInTheMiddle) {
  for (const int width : {120, 200}) {
    bar.setSize(width * audio::look::kGrid, 3 * audio::look::kGrid);
    const int left = KeyOf("to start").getX();
    const int right = bar.findChildWithID("loop length")->getRight();
    EXPECT_NEAR((left + right) / 2, bar.getWidth() / 2, 2 * audio::look::kGrid) << width;
    EXPECT_EQ(bar.findChildWithID("status")->getRight(), bar.getWidth()) << width;
  }
}

// As one piece.
TEST_F(BarTest, TheKeysOfTheTransportAreJoined) {
  const auto corner = [&](const char* id, bool right) {
    auto& key = KeyOf(id);
    const auto shot = key.createComponentSnapshot(key.getLocalBounds(), true, 1.0f);
    return shot.getPixelAt(right ? shot.getWidth() - 2 : 0, 0).getAlpha() == 255;
  };
  EXPECT_EQ(KeyOf("to start").getRight(), KeyOf("play").getX());
  EXPECT_FALSE(corner("to start", false));
  EXPECT_TRUE(corner("play", false));
  EXPECT_TRUE(corner("play", true));
  EXPECT_FALSE(corner("record", true));
}

TEST_F(BarTest, TheDotOfRecordShowsOnItsKey) {
  auto& key = KeyOf("record");
  for (const bool on : {false, true}) {
    key.setToggleState(on, juce::dontSendNotification);
    const auto shot = key.createComponentSnapshot(key.getLocalBounds(), true, 1.0f);
    EXPECT_GE(audio::testing::Contrast(shot.getPixelAt(shot.getWidth() / 2, shot.getHeight() / 2),
                                       shot.getPixelAt(4, shot.getHeight() / 2)),
              3.0f)
        << on;
  }
}

TEST_F(BarTest, ThereIsRoomForEverything) {
  for (const auto* const each : bar.getChildren()) {
    EXPECT_GE(each->getWidth(), (each->getComponentID() == "midi in" ? 2 : 4) * audio::look::kGrid)
        << each->getComponentID();
    EXPECT_TRUE(bar.getLocalBounds().contains(each->getBounds())) << each->getComponentID();
    for (const auto* const other : bar.getChildren())
      EXPECT_TRUE(other == each || !other->getBounds().intersects(each->getBounds()))
          << each->getComponentID();
  }
}

TEST_F(BarTest, EachKeyDoesWhatItSaysAndIsLitMeanwhile) {
  EXPECT_FALSE(IsLit("play"));
  Click("play");
  EXPECT_TRUE(transport.playing());
  EXPECT_TRUE(IsLit("play"));
  EXPECT_FALSE(IsLit("record"));
  Click("record");
  EXPECT_TRUE(transport.recording());
  EXPECT_TRUE(IsLit("record"));
  Click("play");
  EXPECT_FALSE(transport.playing());
  EXPECT_FALSE(IsLit("play"));
  EXPECT_FALSE(IsLit("record"));

  transport.GoTo(kBar);
  Click("to start");
  EXPECT_EQ(transport.position(), 0);

  Click("loop");
  EXPECT_TRUE(transport.looping());
  EXPECT_TRUE(IsLit("loop"));
  Click("loop");
  EXPECT_FALSE(IsLit("loop"));

  EXPECT_FALSE(IsLit("metronome"));
  Click("metronome");
  EXPECT_TRUE(session.metronome());
  EXPECT_TRUE(IsLit("metronome"));

  EXPECT_TRUE(IsLit("count in"));
  Click("count in");
  EXPECT_FALSE(transport.counts_in());
  EXPECT_FALSE(IsLit("count in"));
}

TEST_F(BarTest, SaysWhichBarAndBeat) {
  bar.Tick();
  EXPECT_EQ(bar.place(), "1.1");
  transport.GoTo(2 * kBar + kBeat + 5);
  bar.Tick();
  EXPECT_EQ(bar.place(), "3.2");
  session.Edit("6/8", [](auto& song) { song.meters = {{0, 6, 8}}; });
  transport.GoTo(3 * kBeat + kBeat / 2);
  bar.Tick();
  EXPECT_EQ(bar.place(), "2.2");
}

TEST_F(BarTest, TheTempoIsWhatIsTypedIfItIsOne) {
  EXPECT_EQ(bar.tempo().getText(), "120");
  TypeIn("tempo", "98.5");
  EXPECT_EQ(session.song().tempo, (std::vector<Tempo>{{0, 98.5}}));
  EXPECT_EQ(session.undoes(), "Change Tempo");
  EXPECT_EQ(bar.tempo().getText(), "98.5");
  TypeIn("tempo", "fast");
  EXPECT_EQ(bar.tempo().getText(), "98.5");
  TypeIn("tempo", "5000");
  EXPECT_EQ(session.song().tempo[0].bpm, engine::TempoMap::kFastest);
  EXPECT_EQ(bar.tempo().getText(), "999");
  session.Undo();
  EXPECT_EQ(bar.tempo().getText(), "98.5");
  session.Undo();
  EXPECT_EQ(bar.tempo().getText(), "120");
}

TEST_F(BarTest, AChangeElsewhereLeavesTheTempoBeingTyped) {
  auto& tempo = bar.tempo();
  tempo.showEditor();
  ASSERT_NE(tempo.getCurrentTextEditor(), nullptr);
  tempo.getCurrentTextEditor()->setText("93", false);
  session.AddTrack();
  ASSERT_NE(tempo.getCurrentTextEditor(), nullptr);
  EXPECT_EQ(tempo.getCurrentTextEditor()->getText(), "93");
  tempo.hideEditor(false);
  EXPECT_EQ(session.song().tempo, (std::vector<Tempo>{{0, 93}}));
  EXPECT_EQ(tempo.getText(), "93");
}

TEST_F(BarTest, ACommaIsAPointToo) {
  TypeIn("tempo", "98,5");
  EXPECT_EQ(session.song().tempo, (std::vector<Tempo>{{0, 98.5}}));
}

TEST_F(BarTest, OfTwoTimeSignaturesInOnePlaceTheOneThatIsHeardShowsAndChanges) {
  session.Edit("two", [](auto& song) { song.meters = {{0, 3, 4}, {0, 5, 4}}; });
  const auto ticked = [&] {
    const auto menu = bar.Meters();
    for (juce::PopupMenu::MenuItemIterator each(menu); each.next();)
      if (each.getItem().isTicked) return each.getItem().text;
    return juce::String();
  };
  EXPECT_EQ(ticked(), "5/4");
  const auto menu = bar.Meters();
  for (juce::PopupMenu::MenuItemIterator each(menu); each.next();)
    if (each.getItem().text == "7/8") each.getItem().action();
  EXPECT_EQ(ticked(), "7/8");
}

TEST_F(BarTest, SaysItsNamesAndWhatIsOn) {
  EXPECT_EQ(bar.tempo().getDescription(), "Tempo");
  for (const char* const id :
       {"play", "record", "loop", "metronome", "count in", "computer keyboard"})
    EXPECT_TRUE(KeyOf(id).isToggleable()) << id;
  EXPECT_FALSE(KeyOf("to start").isToggleable());
  EXPECT_EQ(FieldOf("loop start").getDescription(), "Loop Start");
  EXPECT_EQ(FieldOf("loop length").getDescription(), "Loop Length");
}

TEST_F(BarTest, LeavesTheTemposAfterTheFirst) {
  session.Edit("two", [](auto& song) {
    song.tempo = {{kBar, 90}, {0, 100}};
    song.meters = {{kBar, 5, 4}, {0, 3, 4}};
  });
  EXPECT_EQ(bar.tempo().getText(), "100");
  TypeIn("tempo", "110");
  EXPECT_EQ(session.song().tempo, (std::vector<Tempo>{{kBar, 90}, {0, 110}}));
  const auto menu = bar.Meters();
  for (juce::PopupMenu::MenuItemIterator each(menu); each.next();) {
    EXPECT_EQ(each.getItem().isTicked, each.getItem().text == "3/4") << each.getItem().text;
    if (each.getItem().text == "7/8") each.getItem().action();
  }
  EXPECT_EQ(session.song().meters, (std::vector<Meter>{{kBar, 5, 4}, {0, 7, 8}}));
  EXPECT_EQ(session.undoes(), "Change Time Signature");
}

TEST_F(BarTest, ThePlaceIsPaintedAgainAsItChanges) {
  juce::Component window;
  window.setSize(bar.getWidth(), bar.getHeight());
  window.addAndMakeVisible(bar);
  bar.setBufferedToImage(true);
  const auto shot = [&] { return window.createComponentSnapshot(window.getLocalBounds()); };
  const auto before = shot();
  transport.GoTo(2 * kBar);
  bar.Tick();
  const auto after = shot();
  bool same = true;
  for (int y = 0; y < before.getHeight(); ++y)
    for (int x = 0; x < before.getWidth(); ++x)
      same = same && before.getPixelAt(x, y) == after.getPixelAt(x, y);
  EXPECT_FALSE(same);
}

TEST_F(BarTest, ADragChangesTheTempoAsOneEdit) {
  auto& tempo = bar.tempo();
  juce::Component& field = tempo;  // As its mouseUp is public there.
  field.mouseDown(Event(tempo, 20, 20));
  field.mouseDrag(Event(tempo, 10, 20));
  EXPECT_EQ(tempo.getText(), "125");
  EXPECT_EQ(session.song().tempo, (std::vector<Tempo>{{0, 125}}));  // It is heard meanwhile.
  field.mouseDrag(Event(tempo, 0, 20));
  field.mouseUp(Event(tempo, 0, 20));
  EXPECT_EQ(tempo.getText(), "130");
  EXPECT_FALSE(tempo.isBeingEdited());
  EXPECT_EQ(session.undoes(), "Change Tempo");
  session.Undo();
  EXPECT_EQ(tempo.getText(), "120");
  EXPECT_EQ(session.undoes(), "");
}

// Redo has the whole drag too.
TEST_F(BarTest, ADragAfterAnotherGroupIsAnEditOfItsOwn) {
  session.Edit("Record", [](auto& song) { song.tracks[0].name = "Take"; }, session.NewGroup());
  juce::Component& field = bar.tempo();
  field.mouseDown(Event(field, 20, 20));
  field.mouseDrag(Event(field, 10, 20));
  field.mouseDrag(Event(field, 0, 20));
  field.mouseUp(Event(field, 0, 20));
  session.Undo();
  EXPECT_EQ(session.undoes(), "Record");
  EXPECT_EQ(session.song().tracks[0].name, "Take");
  EXPECT_EQ(bar.tempo().getText(), "120");
  session.Redo();
  EXPECT_EQ(bar.tempo().getText(), "130");
}

TEST_F(BarTest, AShakyClickOnTheTempoChangesNothing) {
  juce::Component& field = bar.tempo();
  field.mouseDown(Event(field, 20, 20));
  for (const int y : {18, 23, 20}) field.mouseDrag(Event(field, y, 20));
  EXPECT_EQ(session.undoes(), "");
  EXPECT_EQ(bar.tempo().getText(), "120");
  field.mouseDrag(Event(field, 10, 20));  // And then all of a drag counts.
  EXPECT_EQ(bar.tempo().getText(), "125");
}

TEST_F(BarTest, ATempoBetweenStepsChangesOnlyUpOrDown) {
  TypeIn("tempo", "97.3");
  juce::Component& field = bar.tempo();
  auto aside = Event(field, 20, 20).withNewPosition(juce::Point(60, 20));
  field.mouseDown(Event(field, 20, 20));
  field.mouseDrag(aside);
  EXPECT_EQ(bar.tempo().getText(), "97.3");
}

TEST_F(BarTest, TheRightButtonDoesNotDragTheTempo) {
  juce::Component& field = bar.tempo();
  const auto at = [&](int y) {
    return Event(field, y, 20, juce::ModifierKeys::rightButtonModifier);
  };
  field.mouseDown(at(20));
  field.mouseDrag(at(0));
  EXPECT_EQ(bar.tempo().getText(), "120");
}

TEST_F(BarTest, EachDragOfTheTempoIsAnEditOfItsOwn) {
  auto& tempo = bar.tempo();
  juce::Component& field = tempo;  // As its mouseUp is public there.
  for (int i = 0; i < 2; ++i) {
    field.mouseDown(Event(tempo, 20, 20));
    field.mouseDrag(Event(tempo, 10, 20));
    field.mouseUp(Event(tempo, 10, 20));
  }
  EXPECT_EQ(tempo.getText(), "130");
  session.Undo();
  EXPECT_EQ(tempo.getText(), "125");
}

TEST_F(BarTest, WithShiftADragIsFine) {
  auto& tempo = bar.tempo();
  juce::Component& field = tempo;  // As its mouseUp is public there.
  constexpr int kShift = juce::ModifierKeys::shiftModifier;
  field.mouseDown(Event(tempo, 20, 20, kShift));
  field.mouseDrag(Event(tempo, 10, 20, kShift));
  EXPECT_EQ(tempo.getText(), "120.5");
  field.mouseDrag(Event(tempo, 0, 20));  // From there, and not from where it began.
  EXPECT_EQ(tempo.getText(), "125.5");
}

TEST_F(BarTest, ADragGoesNoFurtherThanTheTempoDoes) {
  auto& tempo = bar.tempo();
  juce::Component& field = tempo;  // As its mouseUp is public there.
  field.mouseDown(Event(tempo, 20, 20));
  field.mouseDrag(Event(tempo, 9999, 20));
  EXPECT_EQ(session.song().tempo[0].bpm, engine::TempoMap::kSlowest);
  field.mouseDrag(Event(tempo, 9989, 20));  // And it comes back at once.
  EXPECT_EQ(session.song().tempo[0].bpm, engine::TempoMap::kSlowest + 5);
}

TEST_F(BarTest, TypesATempoWhereItWas) {
  auto& tempo = bar.tempo();
  const auto ink = [&] {
    const auto shown = tempo.createComponentSnapshot(tempo.getLocalBounds(), true, 1.0f);
    juce::RectangleList<int> drawn;
    for (int y = 0; y < shown.getHeight(); ++y)
      for (int x = 0; x < shown.getWidth(); ++x)
        if (shown.getPixelAt(x, y).getBrightness() > 0.6f && shown.getPixelAt(x, y).getAlpha() > 99)
          drawn.add(x, y, 1, 1);
    return drawn.getBounds();
  };
  const auto before = ink();
  ASSERT_FALSE(before.isEmpty());
  tempo.showEditor();
  auto& editor = *tempo.getCurrentTextEditor();
  editor.setColour(juce::TextEditor::highlightColourId, {});
  editor.setCaretVisible(false);
  EXPECT_EQ(ink().getCentre(), before.getCentre()) << ink().toString() << " " << before.toString();
  tempo.hideEditor(true);
}

TEST_F(BarTest, EachKeySaysWhatItIsUnderTheMouse) {
  for (const char* const id :
       {"to start", "play", "stop", "record", "loop", "metronome", "count in", "meter"})
    EXPECT_EQ(KeyOf(id).getTooltip(), KeyOf(id).getName()) << id;
  EXPECT_EQ(bar.tempo().getTooltip(),
            "Tempo: click to type, or drag up and down, finely with Shift");
}

TEST_F(BarTest, StopStaysAndThenReturnsToTheStart) {
  transport.GoTo(kBar);
  transport.Play();
  Click("stop");
  EXPECT_FALSE(transport.playing());
  transport.GoTo(kBar);  // As there is no engine here that would know where it stopped.
  EXPECT_EQ(transport.position(), kBar);
  Click("stop");
  EXPECT_EQ(transport.position(), 0);
}

// Though the place stays as it was.
TEST_F(BarTest, ThePlaceLosesItsRedOnceARecordingStops) {
  juce::Component window;
  window.setSize(bar.getWidth(), bar.getHeight());
  window.addAndMakeVisible(bar);
  bar.setBufferedToImage(true);
  const int left = KeyOf("record").getRight(), right = KeyOf("loop").getX();
  const auto reddest = [&] {
    const auto shot = window.createComponentSnapshot(window.getLocalBounds());
    int most = 0;
    for (int y = 0; y < shot.getHeight(); ++y)
      for (int x = left; x < right; ++x)
        most = std::max(most, shot.getPixelAt(x, y).getRed() - shot.getPixelAt(x, y).getBlue());
    return most;
  };
  const int before = reddest();
  transport.Record();
  EXPECT_GT(reddest(), before + 50);
  transport.Stop();
  EXPECT_EQ(reddest(), before);
}

TEST_F(BarTest, SaysTheTimeToo) {
  bar.Tick();
  EXPECT_EQ(bar.time(), "0:00.0");
  session.Edit("slower", [](auto& song) { song.tempo = {{0, 60}, {60 * kBeat, 120}}; });
  transport.GoTo(65 * kBeat);
  bar.Tick();
  EXPECT_EQ(bar.time(), "1:02.5");
}

TEST_F(BarTest, TapsSetTheTempoAsOneEdit) {
  bar.Tap(1000);
  EXPECT_EQ(session.undoes(), "");
  bar.Tap(1600);
  EXPECT_EQ(bar.tempo().getText(), "100");
  for (const double at : {2100.0, 2600.0, 3100.0}) bar.Tap(at);
  EXPECT_EQ(bar.tempo().getText(), "114.3");  // Of all of them.
  session.Undo();
  EXPECT_EQ(bar.tempo().getText(), "120");
  EXPECT_EQ(session.undoes(), "");
}

TEST_F(BarTest, TheTapKeyTaps) {
  Click("tap");
  bar.Tap(juce::Time::getMillisecondCounterHiRes() + 600);
  EXPECT_EQ(session.undoes(), "Change Tempo");
}

TEST_F(BarTest, ATapAfterAPauseBeginsAgain) {
  bar.Tap(0);
  bar.Tap(500);
  bar.Tap(9000);
  EXPECT_EQ(bar.tempo().getText(), "120");
  bar.Tap(10000);
  EXPECT_EQ(bar.tempo().getText(), "60");
  session.Undo();
  EXPECT_EQ(bar.tempo().getText(), "120");
}

TEST_F(BarTest, OnlyTheLastTapsCount) {
  double at = 0;
  for (int i = 0; i < 10; ++i) bar.Tap(at += 1000);
  for (int i = 0; i < 8; ++i) bar.Tap(at += 400);
  EXPECT_EQ(bar.tempo().getText(), "150");
}

TEST_F(BarTest, ShowsWhereTheLoopIsAndHowLong) {
  EXPECT_EQ(FieldOf("loop start").getText(), "-");
  EXPECT_EQ(FieldOf("loop length").getText(), "-");
  session.Edit("a loop",
               [](auto& song) { song.loop = engine::Loop{kBar + kBeat, 3 * kBar + 2 * kBeat}; });
  EXPECT_EQ(FieldOf("loop start").getText(), "2.2");
  EXPECT_EQ(FieldOf("loop length").getText(), "2.1");
  session.Edit("3/4", [](auto& song) {
    song.meters = {{0, 3, 4}};
    song.loop = engine::Loop{0, 6 * kBeat};
  });
  EXPECT_EQ(FieldOf("loop start").getText(), "1.1");
  EXPECT_EQ(FieldOf("loop length").getText(), "2.0");
}

// As the numbers on the ruler do.
TEST_F(BarTest, TheLengthCountsTheBarsThatThereAre) {
  session.Edit("meters", [](auto& song) {
    song.meters = {{0, 4, 4}, {kBar, 3, 4}};
    song.loop = engine::Loop{0, kBar + 9 * kBeat};
  });
  EXPECT_EQ(FieldOf("loop length").getText(), "4.0");
  TypeIn("loop length", "2.1");
  EXPECT_EQ(session.song().loop, (engine::Loop{0, kBar + 4 * kBeat}));
  EXPECT_EQ(FieldOf("loop length").getText(), "2.1");
  TypeIn("loop start", "1.4");
  TypeIn("loop length", "1");  // To the last beat of a shorter bar.
  EXPECT_EQ(session.song().loop, (engine::Loop{3 * kBeat, kBar + 3 * kBeat}));
  EXPECT_EQ(FieldOf("loop length").getText(), "1.0");
}

TEST_F(BarTest, ALoopThatEndsInAnotherMeterStopsAtItsBeats) {
  session.Edit("meters", [](auto& song) {
    song.meters = {{0, 7, 8}, {7 * kBeat / 2, 4, 4}};
    song.loop = engine::Loop{0, 7 * kBeat / 2};
  });
  juce::Component& field = FieldOf("loop length");
  field.mouseDown(Event(field, 200, 200));
  field.mouseDrag(Event(field, 200 - 3 * Bar::kPixelsPerBeat / 2, 200));
  EXPECT_EQ(session.song().loop->end % kBeat, kBeat / 2);
  EXPECT_GT(session.song().loop->end, 7 * kBeat / 2);
}

TEST_F(BarTest, SaysSixteenthsWhereThereIsNoBeat) {
  session.Edit("a loop", [](auto& song) {
    song.loop = engine::Loop{kBar + kBeat / 4, kBar + 3 * kBeat / 4};
  });
  EXPECT_EQ(FieldOf("loop start").getText(), "2.1.2");
  EXPECT_EQ(FieldOf("loop length").getText(), "0.0.2");
  TypeIn("loop start", "2.1");
  EXPECT_EQ(session.song().loop, (engine::Loop{kBar, kBar + kBeat / 2}));
  TypeIn("loop length", "0.1.1");
  EXPECT_EQ(session.song().loop, (engine::Loop{kBar, kBar + 5 * kBeat / 4}));
  TypeIn("loop start", "1.2.3");
  EXPECT_EQ(session.song().loop->start, kBeat + kBeat / 2);
}

TEST_F(BarTest, ALoopBeginsOnlyAtABeatThatItsBarHas) {
  session.Edit("a loop", [](auto& song) { song.loop = engine::Loop{kBar, 2 * kBar}; });
  for (const char* const text : {"1.5", "1.9", "1.1.5", "1.0", "1.1.0", "1.1.1.1"}) {
    TypeIn("loop start", text);
    EXPECT_EQ(session.song().loop->start, kBar) << text;
    EXPECT_EQ(FieldOf("loop start").getText(), "2.1") << text;
  }
}

TEST_F(BarTest, ALoopEndsNoLaterThanASongCan) {
  const engine::Loop loop{kBar, 2 * kBar};
  session.Edit("a loop", [&](auto& song) { song.loop = loop; });
  TypeIn("loop length", "9999999");
  EXPECT_EQ(session.song().loop, loop);
  const auto last = juce::String(project::kLongest / kBar);
  TypeIn("loop start", last);
  const engine::Loop late = *session.song().loop;
  EXPECT_LE(late.end, project::kLongest);
  TypeIn("loop length", "9");
  EXPECT_EQ(session.song().loop, late);
  for (const char* const id : {"loop start", "loop length"}) {
    juce::Component& field = FieldOf(id);
    field.mouseDown(Event(field, 200, 200));
    field.mouseDrag(Event(field, -9999, 200));
    EXPECT_LE(session.song().loop->end, project::kLongest) << id;
    EXPECT_GT(session.song().loop->end, project::kLongest - 2 * kBar) << id;
  }
}

TEST_F(BarTest, TheLoopIsAsItIsTyped) {
  session.Edit("a loop", [](auto& song) {
    song.loop = engine::Loop{0, 2 * kBar};
    song.loops = false;
  });
  TypeIn("loop start", "3.2");
  EXPECT_EQ(session.song().loop, (engine::Loop{2 * kBar + kBeat, 4 * kBar + kBeat}));
  EXPECT_EQ(session.undoes(), "Move Loop");
  EXPECT_FALSE(transport.looping());  // That is for the key beside it.
  TypeIn("loop start", "5");
  TypeIn("loop length", "4");
  EXPECT_EQ(session.song().loop, (engine::Loop{4 * kBar, 8 * kBar}));
  EXPECT_EQ(session.undoes(), "Resize Loop");
  TypeIn("loop length", "0,2");
  EXPECT_EQ(session.song().loop, (engine::Loop{4 * kBar, 4 * kBar + 2 * kBeat}));
  for (const char* const text : {"0", "0.0", "-1", "long", "", "9999999999999", "1e99"}) {
    for (const char* const id : {"loop start", "loop length"}) TypeIn(id, text);
    ASSERT_TRUE(session.song().loop);
    EXPECT_EQ(session.song().loop, (engine::Loop{4 * kBar, 4 * kBar + 2 * kBeat})) << text;
    EXPECT_EQ(FieldOf("loop start").getText(), "5.1");
    EXPECT_EQ(FieldOf("loop length").getText(), "0.2");
  }
}

TEST_F(BarTest, TypingMakesALoopIfThereIsNone) {
  transport.GoTo(kBar);
  TypeIn("loop length", "1");
  EXPECT_EQ(session.song().loop, (engine::Loop{kBar, 2 * kBar}));
  session.Undo();
  TypeIn("loop start", "7");
  EXPECT_EQ(session.song().loop, (engine::Loop{6 * kBar, (6 + Transport::kLoopBars) * kBar}));
}

TEST_F(BarTest, DragsMoveAndStretchTheLoopByBeats) {
  session.Edit("a loop", [](auto& song) { song.loop = engine::Loop{kBar, 2 * kBar}; });
  const auto drag = [&](const char* id, int up, int modifiers = 0) {
    juce::Component& field = FieldOf(id);
    field.mouseDown(Event(field, 20, 20, modifiers));
    for (int y = 1; y <= std::abs(up); ++y)
      field.mouseDrag(Event(field, up > 0 ? 20 - y : 20 + y, 20, modifiers));
    field.mouseUp(Event(field, 20 - up, 20, modifiers));
  };
  drag("loop start", 2 * Bar::kPixelsPerBeat);
  EXPECT_EQ(session.song().loop, (engine::Loop{kBar + 2 * kBeat, 2 * kBar + 2 * kBeat}));
  session.Undo();
  EXPECT_EQ(session.song().loop, (engine::Loop{kBar, 2 * kBar}));
  drag("loop length", -Bar::kPixelsPerBeat);
  EXPECT_EQ(session.song().loop, (engine::Loop{kBar, 2 * kBar - kBeat}));
  drag("loop length", -99 * Bar::kPixelsPerBeat);
  EXPECT_EQ(session.song().loop, (engine::Loop{kBar, kBar + kBeat}));
  drag("loop start", -99 * Bar::kPixelsPerBeat);
  EXPECT_EQ(session.song().loop, (engine::Loop{0, kBeat}));
  drag("loop start", Bar::kPixelsPerBeat, juce::ModifierKeys::shiftModifier);
  EXPECT_EQ(session.song().loop, (engine::Loop{kBeat / 4, kBeat / 4 + kBeat}));
}

// A bar after an uneven one doesn't begin at a whole number of beats from the start.
TEST_F(BarTest, ADragOfTheLoopStopsAtTheBeatsOfEachBar) {
  session.Edit("meters", [](auto& song) {
    song.meters = {{0, 7, 8}, {7 * kBeat / 2, 4, 4}};
    song.loop = engine::Loop{0, kBar};
  });
  juce::Component& field = FieldOf("loop start");
  field.mouseDown(Event(field, 200, 200));
  field.mouseDrag(Event(field, 200 - 9 * Bar::kPixelsPerBeat / 2, 200));
  EXPECT_EQ(session.song().loop->start, 7 * kBeat / 2 + kBeat);
  EXPECT_EQ(FieldOf("loop start").getText(), "2.2");
}

TEST_F(BarTest, TheComputersKeysAreSwitchedHere) {
  std::vector<bool> said;
  bar.on_types = [&](bool on) { said.push_back(on); };
  EXPECT_TRUE(IsLit("computer keyboard"));
  Click("computer keyboard");
  EXPECT_FALSE(IsLit("computer keyboard"));
  Click("computer keyboard");
  EXPECT_TRUE(IsLit("computer keyboard"));
  bar.SetTypes(false);  // As it was the last time, which nobody asked for now.
  EXPECT_FALSE(IsLit("computer keyboard"));
  EXPECT_EQ(said, (std::vector<bool>{false, true}));
}

TEST_F(BarTest, AClickOnAStoppedEngineStartsIt) {
  const auto program = juce::File(::testing::TempDir()).getChildFile("bar_test_engine");
  program.deleteFile();
  Session without{program, juce::File(::testing::TempDir()).getChildFile("Other.mqstudio")};
  Transport its{without};
  Bar one{without, its};
  auto& status = dynamic_cast<juce::Button&>(*one.findChildWithID("status"));
  int opened = 0;
  one.on_settings = [&] { ++opened; };
  ASSERT_TRUE(without.engine().stopped());
  EXPECT_EQ(one.status(), "Audio engine stopped");
  EXPECT_EQ(status.getTitle(), one.status());
  EXPECT_EQ(status.getTooltip(), "Audio engine stopped. Click to restart.");
  ASSERT_TRUE(juce::File("/bin/cat").createSymbolicLink(program, true));
  status.onClick();
  EXPECT_FALSE(without.engine().stopped());
  EXPECT_EQ(opened, 0);
  status.onClick();
  EXPECT_EQ(opened, 1);
}

// Which the footer is for.
TEST_F(BarTest, IsTheSameWhicheverTrackIsChosen) {
  session.AddTrack();
  session.Edit("muting", [](auto& song) { song.tracks[0].mix.mute = true; });
  juce::Component window;
  window.setSize(bar.getWidth(), bar.getHeight());
  window.addAndMakeVisible(bar);
  const auto shot = [&](int track) {
    session.Select(track);
    return window.createComponentSnapshot(window.getLocalBounds());
  };
  const auto first = shot(1);
  for (const auto& other : {shot(session.song().tracks[1].id), shot(engine::kMix)})
    for (int y = 0; y < first.getHeight(); ++y)
      for (int x = 0; x < first.getWidth(); ++x)
        ASSERT_EQ(first.getPixelAt(x, y), other.getPixelAt(x, y)) << x << " " << y;
}

// Its words can take all the room that there is, but a meter that wide says no more.
TEST_F(BarTest, TheMeterOfTheLoadIsAsWideAsItsNumbers) {
  bar.setSize(300 * audio::look::kGrid, 5 * audio::look::kGrid);
  auto& status = *bar.findChildWithID("status");
  const auto picture = status.createComponentSnapshot(status.getLocalBounds());
  const int y = picture.getHeight() - 2;
  int width = 0;
  while (width < picture.getWidth() &&
         picture.getPixelAt(picture.getWidth() - 1 - width, y).getAlpha() > 0)
    ++width;
  const juce::Font font(audio::look::Type(audio::look::kSmall));
  for (const char* const numbers : {"CPU 100%  44.1 kHz", "CPU 100%  192 kHz"})
    EXPECT_GE(width, juce::GlyphArrangement::getStringWidthInt(font, numbers)) << numbers;
  EXPECT_LT(width, 20 * audio::look::kGrid);
}

}  // namespace
}  // namespace studio
