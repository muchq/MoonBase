#include "domains/media/apps/studio/lane.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <vector>

namespace studio {
namespace {

using engine::Curve;
using engine::Point;
using Kind = Target::Kind;

constexpr engine::Tick kBeat = engine::kTicksPerBeat;
const Target kPan{Kind::kPan}, kCutoff{Kind::kParameter, 1, "cutoff"},
    kDecay{Kind::kParameter, 9, "decay"};

class LaneTest : public ::testing::Test {
 protected:
  LaneTest() {
    session.Edit("a song", [](auto& song) {
      song.tracks = {
          {.name = "Bass", .instrument = project::Plugin{"VST3", "Moono", "", 0, {}}, .id = 1},
          {.name = "Drums", .instrument = {}, .id = 2}};
      song.tracks[0].effects = {{9, {"VST3", "Echo", "", 0, {}}}};
    });
    session.on_change = [this] { lane.Refresh(); };
    rows.on_change = [this] { lane.Refresh(); };
    lane.setLookAndFeel(&look);
    lane.setSize(640, Rows::kHeight);
    lane.Refresh();
  }
  ~LaneTest() override {
    session.on_change = [] {};
  }

  const project::Track& Track() const { return session.song().tracks[0]; }
  void Draw(const Target& target, const Curve& curve) {
    session.Edit("a curve", [&](auto& song) { SetCurve(song, 1, target, curve); });
  }

  juce::MouseEvent Event(juce::Point<int> at, juce::Point<int> from, int modifiers = 0) {
    const auto now = juce::Time::getCurrentTime();
    const auto held = modifiers & juce::ModifierKeys::rightButtonModifier
                          ? modifiers
                          : modifiers | juce::ModifierKeys::leftButtonModifier;
    return {juce::Desktop::getInstance().getMainMouseSource(),
            at.toFloat(),
            juce::ModifierKeys(held),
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
  void Press(juce::Point<int> at, int modifiers = 0) { lane.mouseDown(Event(at, at, modifiers)); }
  void Move(juce::Point<int> to, juce::Point<int> from, int modifiers = 0) {
    lane.mouseDrag(Event(to, from, modifiers));
  }
  void LetGo(juce::Point<int> at, juce::Point<int> from) { lane.mouseUp(Event(at, from)); }
  void Drag(juce::Point<int> from, juce::Point<int> to, int modifiers = 0) {
    Press(from, modifiers);
    Move(to, from, modifiers);
    LetGo(to, from);
  }
  juce::Point<int> At(double beats, float value) const {
    return lane.PlaceOf({static_cast<engine::Tick>(beats * kBeat), value});
  }

  // Headers are in brackets, what is ticked has a star, and what can't be chosen is in round ones.
  static std::vector<juce::String> Lines(const juce::PopupMenu& menu) {
    std::vector<juce::String> lines;
    for (juce::PopupMenu::MenuItemIterator each(menu); each.next();) {
      const auto& item = each.getItem();
      if (item.isSeparator) continue;
      auto line = item.text + (item.isTicked ? " *" : "");
      if (!item.isEnabled) line = "(" + line + ")";
      lines.push_back(line);
      if (item.subMenu)
        for (const auto& under : Lines(*item.subMenu)) lines.push_back("  " + under);
    }
    return lines;
  }
  void Choose(const juce::String& text) {
    const auto menu = LaneMenu(session, rows, 1);
    for (juce::PopupMenu::MenuItemIterator each(menu, true); each.next();)
      if (each.getItem().text == text && each.getItem().action) return each.getItem().action();
    ADD_FAILURE() << "no " << text;
  }

  const juce::ScopedJuceInitialiser_GUI juce_;
  Session session{juce::File("/nonexistent"),
                  juce::File(::testing::TempDir()).getChildFile("Untitled.mqstudio")};
  audio::look::LookAndFeel look{audio::look::kRust};
  Rows rows;
  Ruler ruler{0};  // 16 pixels to a beat.
  Lane lane{session, rows, ruler, 1};
};

TEST_F(LaneTest, EachCurveIsWhereTheSongKeepsIt) {
  auto song = session.song();
  const auto& track = song.tracks[0];
  const Curve curve{{0, 0.5f}};
  for (const auto& target : {Target(), kPan, kCutoff, kDecay}) {
    EXPECT_TRUE(CurveOf(song, 1, target).empty());
    SetCurve(song, 1, target, curve);
    EXPECT_EQ(CurveOf(song, 1, target), curve);
  }
  EXPECT_EQ(project::CurvesOf(track), (engine::Curves{curve, curve, {{"cutoff", curve}}}));
  EXPECT_EQ(track.effects[0].plugin.curves, (engine::ParameterCurves{{"decay", curve}}));
  // An empty one couldn't be saved.
  for (const auto& target : {Target(), kPan, kCutoff, kDecay}) SetCurve(song, 1, target, {});
  EXPECT_EQ(track, Track());
}

TEST_F(LaneTest, ALaneMakesRoomUnderItsTrack) {
  const auto& song = session.song();
  EXPECT_EQ(rows.TopOf(song, 1), Rows::kHeight);
  rows.Open(session.song(), 1);
  EXPECT_TRUE(rows.open(1));
  EXPECT_EQ(rows.HeightOf(1), 2 * Rows::kHeight);
  EXPECT_EQ(rows.TopOf(song, 0), 0);
  EXPECT_EQ(rows.TopOf(song, 1), 2 * Rows::kHeight);
  EXPECT_EQ(rows.TopOf(song, 2), 3 * Rows::kHeight);
  const auto at = [&](int y) { return rows.At(song, y); };
  EXPECT_EQ(at(-5), 0u);
  EXPECT_EQ(at(2 * Rows::kHeight - 1), 0u);
  EXPECT_EQ(at(2 * Rows::kHeight), 1u);
  EXPECT_EQ(at(3 * Rows::kHeight), 2u);
  EXPECT_EQ(at(4 * Rows::kHeight), 3u);
  // The mix is after them.
  rows.Open(session.song(), engine::kMix);
  EXPECT_EQ(rows.TopOfTrack(song, engine::kMix), 3 * Rows::kHeight);
  EXPECT_EQ(rows.TopOf(song, 3), 5 * Rows::kHeight);
  EXPECT_EQ(at(5 * Rows::kHeight - 1), 2u);
  EXPECT_EQ(at(5 * Rows::kHeight), 3u);
  rows.Close(engine::kMix);
  rows.Close(1);
  EXPECT_EQ(rows.TopOf(song, 1), Rows::kHeight);
}

TEST_F(LaneTest, ShowsTheVolumeOnceWhatItWasForHasGone) {
  rows.Open(session.song(), 1, kDecay);
  EXPECT_EQ(rows.Shown(session.song(), 1), kDecay);
  session.RemoveEffect(9);
  EXPECT_EQ(rows.Shown(session.song(), 1), Target());
  session.Undo();
  EXPECT_EQ(rows.Shown(session.song(), 1), kDecay);
}

TEST_F(LaneTest, TheMenuHasWhatCanMove) {
  EXPECT_EQ(Lines(LaneMenu(session, rows, 1)),
            (std::vector<juce::String>{"Volume *", "Pan", "Modulation",
                                       "  (No modulator tracks (Out menu > Use as Modulator))",
                                       "(Clear Automation)"}));
  Draw(kPan, {{0, 0.5f}});
  Draw(kCutoff, {{0, 0.5f}});
  Draw(kDecay, {{0, 0.5f}});
  const auto dot = juce::String::charToString(0x2022);
  // By their IDs, as no plug-in is loaded that has names for them.
  Choose("decay " + dot);
  EXPECT_EQ(rows.Shown(session.song(), 1), kDecay);
  EXPECT_EQ(Lines(LaneMenu(session, rows, 1)),
            (std::vector<juce::String>{"Volume", "Pan " + dot, "Moono", "  cutoff " + dot, "Echo *",
                                       "  decay " + dot + " *", "Modulation",
                                       "  (No modulator tracks (Out menu > Use as Modulator))",
                                       "Clear Automation"}));
  Choose("Clear Automation");
  EXPECT_TRUE(Track().effects[0].plugin.curves.empty());
  EXPECT_FALSE(Track().curves.pan.empty());
  EXPECT_EQ(session.undoes(), "Clear decay Automation");
}

TEST_F(LaneTest, TheMenuOfTheMixHasItsEffects) {
  session.Edit("an effect", [](auto& song) {
    song.effects = {{8, {"VST3", "Limit", "", 0, {}, {{"most", {{0, 0.5f}}}}}}};
  });
  const auto dot = juce::String::charToString(0x2022);
  EXPECT_EQ(Lines(LaneMenu(session, rows, engine::kMix)),
            (std::vector<juce::String>{"Volume *", "Pan", "Limit", "  most " + dot, "Modulation",
                                       "  (No modulator tracks (Out menu > Use as Modulator))",
                                       "(Clear Automation)"}));
}

// It can go only where the send itself goes.
TEST_F(LaneTest, ASendHasALevelToDraw) {
  const Target to{.kind = Kind::kSend, .bus = 3};
  session.Edit("a send", [](auto& song) {
    song.tracks.push_back({.name = "Hall", .instrument = {}, .id = 3, .bus = true});
    song.tracks[0].sends = {{3, -12.0}};
  });
  Choose("Send to Hall");
  EXPECT_EQ(rows.Shown(session.song(), 1), to);
  // Nothing moves a send but its curve.
  EXPECT_EQ(Lines(LaneMenu(session, rows, 1)),
            (std::vector<juce::String>{"Volume", "Pan", "Send to Hall *", "(Clear Automation)"}));
  Drag(At(2, -6.0f), At(2, -6.0f));
  const auto& send = session.song().tracks[0].sends[0];
  ASSERT_EQ(send.curve.size(), 1u);
  EXPECT_NEAR(send.curve[0].value, -6.0f, 1.5f);
  EXPECT_EQ(send.level, -12.0);
  Choose("Clear Automation");
  EXPECT_TRUE(session.song().tracks[0].sends[0].curve.empty());
  session.Edit("no send", [](auto& song) { song.tracks[0].sends.clear(); });
  EXPECT_EQ(rows.Shown(session.song(), 1), Target());
}

TEST_F(LaneTest, TheMenuHasWhatMovesIt) {
  session.Edit("a mover", [](auto& song) {
    song.tracks.push_back({.name = "Sweep", .instrument = {}, .id = 3, .mover = true});
  });
  const auto line = [&](const juce::String& text) {
    const auto lines = Lines(LaneMenu(session, rows, 1));
    return std::ranges::count(lines, text);
  };
  EXPECT_EQ(line("  Sweep 1"), 1);
  Draw(kCutoff, {{0, 0.5f}});
  SetMovedBy(session, 1, kCutoff, 3, 0, 0.5f);
  const auto dot = juce::String::charToString(0x2022);
  EXPECT_EQ(line("  Sweep 1"), 1);  // As this is about the volume.
  EXPECT_EQ(line("  cutoff " + dot), 1);
  rows.Open(session.song(), 1, kCutoff);
  EXPECT_EQ(line("  Sweep 1, +50% *"), 1);
  Choose("Clear Automation and Modulation");
  EXPECT_EQ(session.undoes(), "Clear cutoff Automation and Modulation");
  EXPECT_TRUE(Track().instrument->signals.empty());
  SetMovedBy(session, 1, kPan, 3, 0, 0.5f);
  EXPECT_EQ(line("Pan " + dot), 1);
  rows.Open(session.song(), 1, kPan);
  EXPECT_EQ(line("(Clear Automation)"), 1);  // It has none, and does without.
}

TEST_F(LaneTest, SaysWhatMovesIt) {
  session.Edit("a mover", [](auto& song) {
    song.tracks.push_back({.name = "Sweep", .instrument = {}, .id = 3, .mover = true});
  });
  const auto picture = [&] {
    const auto image = lane.createComponentSnapshot(lane.getLocalBounds());
    juce::MemoryOutputStream out;
    juce::PNGImageFormat().writeImageToStream(image, out);
    return out.getMemoryBlock();
  };
  const auto before = picture();
  SetMovedBy(session, 1, {Kind::kVolume}, 3, 0, 0.5f);
  EXPECT_NE(picture(), before);
  EXPECT_EQ(lane.getDescription(), "Modulated by Sweep 1 +33.0 dB");
}

TEST_F(LaneTest, AClickAddsAPointOnTheBeat) {
  Drag(At(2.3, -20.0f), At(2.3, -20.0f));
  ASSERT_EQ(Track().curves.volume.size(), 1u);
  EXPECT_EQ(Track().curves.volume[0].at, 2 * kBeat);
  EXPECT_NEAR(Track().curves.volume[0].value, -20.0f, 1.0f);
  EXPECT_EQ(lane.chosen(), 0u);
  EXPECT_EQ(session.undoes(), "Add Point");
  Drag(At(0.6, -30.0f), At(0.6, -30.0f), juce::ModifierKeys::altModifier);
  EXPECT_NEAR(static_cast<double>(Track().curves.volume[0].at), 0.6 * kBeat, 60);
  EXPECT_EQ(lane.chosen(), 0u);
  EXPECT_EQ(Track().curves.volume[1].at, 2 * kBeat);
}

TEST_F(LaneTest, ADragIsOneEditAndMovesNoPointPastAnother) {
  const Curve before{{0, 0.0f}, {4 * kBeat, 0.0f}, {8 * kBeat, 0.0f}};
  Draw({}, before);
  const auto from = At(4, 0.0f);
  Press(from);
  Move(At(5, -20.0f), from);
  EXPECT_EQ(Track().curves.volume, before);
  EXPECT_NEAR(lane.curve()[1].value, -20.0f, 1.0f);
  EXPECT_EQ(lane.curve()[1].at, 5 * kBeat);
  Move(At(30, -20.0f), from);
  EXPECT_EQ(lane.curve()[1].at, 8 * kBeat);
  Move(At(0, 0.0f).translated(-90, -900), from);
  EXPECT_EQ(lane.curve()[1], (Point{0, 6.0f}));
  LetGo(At(5, -20.0f), from);
  EXPECT_EQ(Track().curves.volume, (Curve{{0, 0.0f}, {0, 6.0f}, {8 * kBeat, 0.0f}}));
  EXPECT_EQ(lane.chosen(), 1u);
  EXPECT_EQ(session.undoes(), "Move Point");
  session.Undo();
  EXPECT_EQ(Track().curves.volume, before);
  EXPECT_FALSE(lane.chosen());
}

TEST_F(LaneTest, AHandThatShakesMovesNothing) {
  Draw({}, {{100, -10.0f}});  // Not on a beat.
  const auto from = lane.PlaceOf({100, -10.0f}).translated(2, 2);
  Drag(from, from.translated(kShake - 1, 0));
  EXPECT_EQ(Track().curves.volume, (Curve{{100, -10.0f}}));
  EXPECT_EQ(lane.chosen(), 0u);
  EXPECT_EQ(session.undoes(), "a curve");
}

TEST_F(LaneTest, StraightUpItKeepsItsTime) {
  Draw({}, {{100, -30.0f}});
  const auto from = lane.PlaceOf({100, -30.0f});
  Drag(from, from.translated(0, -20));
  EXPECT_EQ(Track().curves.volume[0].at, 100);
  EXPECT_GT(Track().curves.volume[0].value, -20.0f);
}

TEST_F(LaneTest, ANewPointDraggedToTheNextOnesBeatStaysBeforeIt) {
  Draw({}, {{0, 0.0f}, {4 * kBeat, 0.0f}});
  Drag(At(3, -20.0f), At(6, -20.0f));
  const auto& curve = Track().curves.volume;
  ASSERT_EQ(curve.size(), 3u);
  EXPECT_EQ(curve[1].at, 4 * kBeat);
  EXPECT_NEAR(curve[1].value, -20.0f, 1.0f);
  EXPECT_EQ(curve[2], (Point{4 * kBeat, 0.0f}));
  EXPECT_EQ(lane.chosen(), 1u);
}

TEST_F(LaneTest, ASecondPointOnABeatMakesAStep) {
  Draw({}, {{2 * kBeat, 0.0f}});
  Drag(At(2.3, -40.0f), At(2.3, -40.0f));
  ASSERT_EQ(Track().curves.volume.size(), 2u);
  EXPECT_EQ(Track().curves.volume[0], (Point{2 * kBeat, 0.0f}));
  EXPECT_EQ(Track().curves.volume[1].at, 2 * kBeat);
  EXPECT_EQ(lane.chosen(), 1u);
}

TEST_F(LaneTest, WithShiftItMovesATenthAsFar) {
  Draw({}, {{0, -30.0f}});
  const auto from = At(0, -30.0f);
  Drag(from, from.translated(0, -20));
  const float far = Track().curves.volume[0].value + 30.0f;
  EXPECT_GT(far, 10.0f);
  session.Undo();
  Drag(from, from.translated(0, -20), juce::ModifierKeys::shiftModifier);
  EXPECT_NEAR(Track().curves.volume[0].value + 30.0f, far / 10, 0.1f);
}

TEST_F(LaneTest, DeletesThePointThatIsChosen) {
  int choices = 0;
  lane.on_choose = [&] { ++choices; };
  Draw({}, {{0, -30.0f}, {4 * kBeat, 0.0f}});
  Drag(At(4, 0.0f), At(4, 0.0f));
  EXPECT_EQ(choices, 1);
  lane.Delete();
  EXPECT_EQ(Track().curves.volume, (Curve{{0, -30.0f}}));
  EXPECT_FALSE(lane.chosen());
  lane.Delete();  // None is chosen.
  EXPECT_EQ(Track().curves.volume.size(), 1u);
  Drag(At(0, -30.0f), At(0, -30.0f));
  lane.Unchoose();
  EXPECT_FALSE(lane.chosen());
}

// A parameter needs one for what moves it to add to.
TEST_F(LaneTest, KeepsTheLastPointOfWhatIsMoved) {
  session.Edit("a mover", [](auto& song) {
    song.tracks.push_back({.name = "Sweep", .instrument = {}, .id = 3, .mover = true});
  });
  const Curve two{{0, 0.5f}, {4 * kBeat, 0.5f}};
  rows.Open(session.song(), 1, kCutoff);
  Draw(kCutoff, two);
  SetMovedBy(session, 1, kCutoff, 3, 0, 0.5f);
  const auto remove = [&](double beats) {
    Drag(At(beats, 0.5f), At(beats, 0.5f));
    lane.Delete();
    return Track().instrument->curves.at("cutoff").size();
  };
  EXPECT_EQ(remove(4), 1u);
  EXPECT_EQ(remove(0), 1u);
  EXPECT_EQ(lane.curve().size(), 1u);
  EXPECT_EQ(Track().instrument->signals.size(), 1u);
}

// They would change nothing, as it isn't heard.
TEST_F(LaneTest, AMoverHasNoVolumeOrPan) {
  session.Select(1);
  session.SetMover(true);
  EXPECT_EQ(rows.Shown(session.song(), 1), Target{Kind::kNothing});
  EXPECT_TRUE(Lines(LaneMenu(session, rows, 1)).empty());
  EXPECT_EQ(lane.getTitle(), "Bass: Choose a Parameter");
  const auto before = session.song();
  Drag(At(1, 0.5f), At(2, 0.5f));
  lane.Delete();
  EXPECT_EQ(session.song(), before);
  rows.Open(session.song(), 1, kPan);
  EXPECT_EQ(rows.Shown(session.song(), 1), Target{Kind::kNothing});
  Draw(kCutoff, {{0, 0.5f}});
  const auto dot = juce::String::charToString(0x2022);
  EXPECT_EQ(Lines(LaneMenu(session, rows, 1)),
            (std::vector<juce::String>{"Moono", "  cutoff " + dot}));
  Choose("cutoff " + dot);
  EXPECT_EQ(rows.Shown(session.song(), 1), kCutoff);
  session.SetMover(false);
  rows.Open(session.song(), 1, kPan);
  EXPECT_EQ(rows.Shown(session.song(), 1), kPan);
}

TEST_F(LaneTest, ADragEndsIfTheCurveChangesUnderIt) {
  Draw({}, {{4 * kBeat, 0.0f}});
  const auto from = At(4, 0.0f);
  Press(from);
  Move(At(5, -20.0f), from);
  Draw({}, {{0, -5.0f}});
  Move(At(6, -20.0f), from);
  LetGo(At(6, -20.0f), from);
  EXPECT_EQ(Track().curves.volume, (Curve{{0, -5.0f}}));
  EXPECT_FALSE(lane.chosen());
}

TEST_F(LaneTest, APointCannotBeDeletedWhileItIsHeld) {
  const auto at = At(4, 0.0f);
  Press(at);  // Which would be the first.
  lane.Delete();
  LetGo(at, at);
  EXPECT_EQ(Track().curves.volume.size(), 1u);
  EXPECT_EQ(lane.chosen(), 0u);

  const Curve before{{0, -30.0f}, {8 * kBeat, -30.0f}};
  Draw({}, before);
  Press(at);  // Between the two.
  lane.Delete();
  LetGo(at, at);
  EXPECT_EQ(Track().curves.volume.size(), 3u);
  session.Undo();
  EXPECT_EQ(Track().curves.volume, before);

  Press(At(8, -30.0f));
  Move(at, At(8, -30.0f));
  lane.Delete();
  LetGo(at, At(8, -30.0f));
  EXPECT_EQ(Track().curves.volume.size(), 2u);
  EXPECT_EQ(Track().curves.volume[1].at, 4 * kBeat);
  lane.Delete();
  EXPECT_EQ(Track().curves.volume.size(), 1u);
}

TEST_F(LaneTest, ChoosesItsTrackAndLeavesTheOtherButtonAlone) {
  session.Select(2);
  Press(At(4, 0.0f), juce::ModifierKeys::rightButtonModifier);
  LetGo(At(4, 0.0f), At(4, 0.0f));
  EXPECT_TRUE(Track().curves.volume.empty());
  EXPECT_EQ(session.track(), 2);
  Drag(At(4, 0.0f), At(4, 0.0f));
  EXPECT_EQ(session.track(), 1);
}

TEST_F(LaneTest, EachHasItsOwnScale) {
  const auto top = At(0, 6.0f).y, bottom = At(0, -60.0f).y;
  EXPECT_GT(top, 2);  // So that a point there can be seen.
  EXPECT_LT(bottom, Rows::kHeight - 2);
  EXPECT_LT(top, Rows::kHeight / 5);
  EXPECT_GT(bottom, Rows::kHeight * 4 / 5);
  Draw(kPan, {{0, 0.0f}});
  rows.Open(session.song(), 1, kPan);
  EXPECT_EQ(At(0, 1.0f).y, top);  // To the right is up.
  EXPECT_EQ(At(0, -1.0f).y, bottom);
  Draw(kDecay, {{0, 0.0f}});
  rows.Open(session.song(), 1, kDecay);
  EXPECT_EQ(At(0, 1.0f).y, top);
  EXPECT_EQ(At(0, 0.0f).y, bottom);
}

TEST_F(LaneTest, DrawsTheCurve) {
  const auto colour = [&](double beats, float value) {
    return lane.createComponentSnapshot(lane.getLocalBounds(), true, 1.0f)
        .getPixelAt(At(beats, value).x, At(beats, value).y);
  };
  Draw({}, {{0, -50.0f}, {8 * kBeat, 0.0f}});
  EXPECT_GT(colour(4, -25.0f).getAlpha(), colour(4, 0.0f).getAlpha());
  EXPECT_GT(colour(20, 0.0f).getAlpha(), colour(20, -25.0f).getAlpha() + 40);
  ruler.left = 6 * kBeat;  // Between its points.
  EXPECT_GT(colour(7, -6.25f).getAlpha(), colour(7, 5.0f).getAlpha());
}

TEST_F(LaneTest, WithoutACurveItShowsWhereTheFaderIs) {
  session.Edit("mixing", [](auto& song) { song.tracks[0].mix.volume = -20.0; });
  const auto image = lane.createComponentSnapshot(lane.getLocalBounds(), true, 1.0f);
  const auto at = At(30, -20.0f);
  EXPECT_GT(image.getPixelAt(at.x, at.y).getAlpha(), image.getPixelAt(at.x, at.y - 3).getAlpha());
}

TEST_F(LaneTest, ThatOfASendAndOfTheMixShowWhereTheFaderIsToo) {
  session.Edit("mixing", [](auto& song) {
    song.tracks.push_back({.name = "Hall", .instrument = {}, .id = 3, .bus = true});
    song.tracks[0].sends = {{3, -20.0}};
    song.mix.volume = -20.0;
  });
  rows.Open(session.song(), 1, {.kind = Target::Kind::kSend, .bus = 3});
  Lane mix{session, rows, ruler, engine::kMix};
  mix.setLookAndFeel(&look);
  mix.setBounds(lane.getBounds());
  mix.Refresh();
  EXPECT_EQ(mix.getTitle(), "Master: Volume");
  for (auto* const each : {&lane, &mix}) {
    const auto image = each->createComponentSnapshot(each->getLocalBounds(), true, 1.0f);
    const auto at = At(30, -20.0f);
    EXPECT_GT(image.getPixelAt(at.x, at.y).getAlpha(), image.getPixelAt(at.x, at.y - 3).getAlpha())
        << each->getTitle();
  }
}

TEST_F(LaneTest, SaysTheValueBesideThePointWhereThereIsRoom) {
  const auto painted = [&](juce::Rectangle<int> area) {
    const auto image = lane.createComponentSnapshot(area, true, 1.0f);
    const auto well = image.getPixelAt(0, 0);
    int count = 0;
    for (int x = 0; x < image.getWidth(); ++x)
      for (int y = 0; y < image.getHeight(); ++y) count += image.getPixelAt(x, y) != well;
    return count;
  };
  // Not where the curve is, which goes straight across from the point.
  const auto left = [](juce::Point<int> at) { return juce::Rectangle(at.x - 60, at.y - 7, 50, 5); };
  const auto right = [](juce::Point<int> at) {
    return juce::Rectangle(at.x + 10, at.y - 7, 50, 5);
  };
  for (const double beat : {10.0, 39.0}) {
    const auto at = At(beat, -30.0f);
    Press(at);
    EXPECT_EQ(painted(left(at)) > 0, beat == 39.0);
    if (beat == 10.0) EXPECT_GT(painted(right(at)), 0);
    LetGo(at, at);
    EXPECT_EQ(painted(left(at)), 0);
    session.Undo();
  }
}

TEST(TextTest, SaysHowLoudAndWhere) {
  EXPECT_EQ(VolumeText(-60), "-inf dB");
  EXPECT_EQ(VolumeText(1.5), "+1.5 dB");
  EXPECT_EQ(PanText(0), "Center");
  EXPECT_EQ(PanText(-0.5), "50L");
}

}  // namespace
}  // namespace studio
