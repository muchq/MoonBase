#include "domains/media/apps/studio/bar.h"

#include <gtest/gtest.h>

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
  void Type(const juce::String& text) { bar.tempo().setText(text, juce::sendNotificationSync); }

  const juce::ScopedJuceInitialiser_GUI juce_;
  Session session{juce::File("/nonexistent/engine"),
                  juce::File(::testing::TempDir()).getChildFile("Untitled.mqstudio")};
  Transport transport{session};
  audio::look::LookAndFeel look{audio::look::kRust};
  Bar bar{session, transport};
};

TEST_F(BarTest, ThereIsRoomForEverything) {
  for (const auto* const each : bar.getChildren()) {
    EXPECT_GE(each->getWidth(), 5 * audio::look::kGrid) << each->getComponentID();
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
  Type("98.5");
  EXPECT_EQ(session.song().tempo, (std::vector<Tempo>{{0, 98.5}}));
  EXPECT_EQ(session.undoes(), "Change Tempo");
  EXPECT_EQ(bar.tempo().getText(), "98.5");
  Type("fast");
  EXPECT_EQ(bar.tempo().getText(), "98.5");
  Type("5000");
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
  Type("98,5");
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
  for (const char* const id : {"play", "record", "loop", "metronome", "count in"})
    EXPECT_TRUE(KeyOf(id).isToggleable()) << id;
  EXPECT_FALSE(KeyOf("to start").isToggleable());
}

TEST_F(BarTest, LeavesTheTemposAfterTheFirst) {
  session.Edit("two", [](auto& song) {
    song.tempo = {{kBar, 90}, {0, 100}};
    song.meters = {{kBar, 5, 4}, {0, 3, 4}};
  });
  EXPECT_EQ(bar.tempo().getText(), "100");
  Type("110");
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
  Type("97.3");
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
       {"to start", "play", "record", "loop", "metronome", "count in", "meter"})
    EXPECT_EQ(KeyOf(id).getTooltip(), KeyOf(id).getName()) << id;
  EXPECT_EQ(bar.tempo().getTooltip(),
            "Tempo: click to type, or drag up and down, finely with Shift");
}

}  // namespace
}  // namespace studio
