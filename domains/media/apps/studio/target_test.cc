#include "domains/media/apps/studio/target.h"

#include <gtest/gtest.h>

#include <vector>

namespace studio {
namespace {

using engine::Curve;
using engine::Signal;
using Kind = Target::Kind;
using To = engine::Signal::To;

const Target kVolume{Kind::kVolume}, kPan{Kind::kPan}, kCutoff{Kind::kParameter, 1, "cutoff"},
    kDecay{Kind::kParameter, 9, "decay"};
constexpr float kDecibels = 66.0f;  // From the least to the most that a volume can be.

class TargetTest : public ::testing::Test {
 protected:
  TargetTest() {
    session.Edit("a song", [](auto& song) {
      const project::Plugin plugin{"VST3", "Moono", "", 0, {}};
      song.tracks = {{.name = "Bass", .instrument = plugin, .id = 1},
                     {.name = "Drums", .instrument = {}, .id = 2, .bus = true},
                     {.name = "Sweep", .instrument = plugin, .id = 3},
                     {.name = "Pulse", .instrument = plugin, .id = 4}};
      song.tracks[0].effects = {{9, {"VST3", "Echo", "", 0, {}}}};
      song.tracks[0].instrument->curves["cutoff"] = {{0, 0.5f}};
      song.tracks[0].effects[0].plugin.curves["decay"] = {{0, 0.5f}};
      song.effects = {{8, {"VST3", "Limit", "", 0, {}, {{"most", {{0, 0.5f}}}}}}};
      project::SetMover(song, 3, true);
      project::SetMover(song, 4, true);
    });
  }

  // What can't be chosen is in round brackets, and what is ticked has a star.
  static std::vector<juce::String> Lines(const juce::PopupMenu& menu) {
    std::vector<juce::String> lines;
    for (juce::PopupMenu::MenuItemIterator each(menu); each.next();) {
      const auto& item = each.getItem();
      const auto line = item.text + (item.isTicked ? " *" : "");
      lines.push_back(item.isEnabled ? line : "(" + line + ")");
    }
    return lines;
  }
  void Choose(const Target& target, const juce::String& from, const juce::String& depth) {
    const auto menu = MovedByMenu(session, 1, target);
    for (juce::PopupMenu::MenuItemIterator each(menu); each.next();) {
      if (each.getItem().text != from) continue;
      ASSERT_NE(each.getItem().subMenu, nullptr);
      const juce::PopupMenu depths = *each.getItem().subMenu;
      for (juce::PopupMenu::MenuItemIterator far(depths); far.next();)
        if (far.getItem().text == depth) return far.getItem().action();
    }
    ADD_FAILURE() << "no " << from << ", " << depth;
  }
  const project::Track& Bass() const { return session.song().tracks[0]; }

  const juce::ScopedJuceInitialiser_GUI juce_;
  Session session{juce::File("/nonexistent"),
                  juce::File(::testing::TempDir()).getChildFile("Untitled.mqstudio")};
};

TEST_F(TargetTest, SaysHowFarInItsOwnTerms) {
  EXPECT_EQ(DepthText(Kind::kVolume, 12 / kDecibels), "+12.0 dB");
  EXPECT_EQ(DepthText(Kind::kVolume, -60 / kDecibels), "-60.0 dB");
  EXPECT_EQ(DepthText(Kind::kPan, 0.25f), "50% right");
  EXPECT_EQ(DepthText(Kind::kPan, -0.5f), "100% left");
  EXPECT_EQ(DepthText(Kind::kParameter, 0.5f), "+50%");
  EXPECT_EQ(DepthText(Kind::kParameter, -0.25f), "-25%");
}

TEST_F(TargetTest, AnOutputMovesItAsFarAsIsChosen) {
  EXPECT_EQ(MovedBy(session, 1, kVolume), "");
  // By the numbers of its outputs, as no plug-in is loaded that has names for them.
  EXPECT_EQ(Lines(MovedByMenu(session, 1, kVolume)),
            (std::vector<juce::String>{"Sweep 1", "Pulse 1"}));
  Choose(kVolume, "Sweep 1", "-12.0 dB");
  EXPECT_EQ(session.undoes(), "changing what moves Volume");
  ASSERT_EQ(Bass().curves.signals.size(), 1u);
  EXPECT_EQ(Bass().curves.signals[0], (Signal{3, 0, To::kVolume, {}, -12 / kDecibels}));
  EXPECT_EQ(MovedBy(session, 1, kVolume), "Sweep 1 -12.0 dB");
  EXPECT_EQ(MovedBy(session, 1, kPan), "");
  EXPECT_EQ(Lines(MovedByMenu(session, 1, kVolume)),
            (std::vector<juce::String>{"Sweep 1, -12.0 dB *", "Pulse 1"}));
  Choose(kVolume, "Pulse 1", "+6.0 dB");
  EXPECT_EQ(MovedBy(session, 1, kVolume), "Sweep 1 -12.0 dB, Pulse 1 +6.0 dB");
  Choose(kVolume, "Sweep 1, -12.0 dB", "Off");
  EXPECT_EQ(MovedBy(session, 1, kVolume), "Pulse 1 +6.0 dB");
  Choose(kPan, "Pulse 1", "100% left");
  EXPECT_EQ(Bass().curves.signals.back(), (Signal{4, 0, To::kPan, {}, -0.5f}));
  // An output that its plug-in no longer has, say, can still be let go of.
  SetMovedBy(session, 1, kPan, 3, 2, 0.5f);
  EXPECT_EQ(Lines(MovedByMenu(session, 1, kPan)),
            (std::vector<juce::String>{"Sweep 1", "Sweep 2", "Sweep 3, 100% right *",
                                       "Pulse 1, 100% left *"}));
}

TEST(OutputsInOrderTest, ThoseOfAModulatorComeBeforeWhatItSoundsLike) {
  EXPECT_EQ(OutputsInOrder(5, 2), (std::vector{2, 3, 4, 0, 1}));
  EXPECT_EQ(OutputsInOrder(2, 2), (std::vector{0, 1}));
  EXPECT_EQ(OutputsInOrder(1, 2), std::vector{0});
  EXPECT_EQ(OutputsInOrder(3, 0), (std::vector{0, 1, 2}));
}

TEST_F(TargetTest, KeepsTheCurveOfAParameter) {
  Choose(kCutoff, "Sweep 1", "+50%");
  const auto moono = [&]() -> auto& { return *Bass().instrument; };
  EXPECT_EQ(moono().signals, (std::vector<Signal>{{3, 0, To::kParameter, "cutoff", 0.5f}}));
  EXPECT_EQ(moono().curves.at("cutoff"), (Curve{{0, 0.5f}}));
  Choose(kCutoff, "Sweep 1, +50%", "Off");
  EXPECT_TRUE(moono().signals.empty() && moono().curves.empty());
  const Curve curve{{0, 0.25f}, {960, 0.75f}};
  session.Edit("a curve", [&](auto& song) { SetCurve(song, 1, kDecay, curve); });
  Choose(kDecay, "Sweep 1", "-25%");
  const auto echo = [&]() -> auto& { return Bass().effects[0].plugin; };
  EXPECT_EQ(echo().curves.at("decay"), curve);
  EXPECT_EQ(MovedBy(session, 1, kDecay), "Sweep 1 -25%");
  Choose(kDecay, "Sweep 1, -25%", "Off");
  EXPECT_EQ(echo().curves.at("decay"), curve);
}

// Or it would be put where nobody had it.
TEST_F(TargetTest, NothingMovesAKnobWhosePlaceIsNotKnownYet) {
  const Target unknown{Kind::kParameter, 1, "unknown"};
  EXPECT_EQ(Lines(MovedByMenu(session, 1, unknown)),
            (std::vector<juce::String>{"(Its plug-in isn't here to say where it is)"}));
  SetMovedBy(session, 1, unknown, 3, 0, 0.5f);
  EXPECT_EQ(session.undoes(), "a song");
}

TEST_F(TargetTest, WithoutItsCurveNothingMovesAParameter) {
  SetMovedBy(session, 1, kCutoff, 3, 0, 0.5f);
  SetMovedBy(session, 1, kVolume, 3, 0, 0.5f);
  session.Edit("no curves", [](auto& song) {
    SetCurve(song, 1, kCutoff, {});
    SetCurve(song, 1, kVolume, {});
  });
  EXPECT_TRUE(Bass().instrument->signals.empty());
  EXPECT_EQ(Bass().curves.signals.size(), 1u);
  EXPECT_TRUE(project::Check(session.song()).wasOk());
}

TEST_F(TargetTest, OffersOnlyWhatIsNotMovedByIt) {
  session.Edit("one moves the other", [](auto& song) {
    for (size_t i : {2, 3}) song.tracks[i].instrument->curves["rate"] = {{0, 0.0f}};
    project::SetSignal(*song.tracks[3].instrument, {3, 0, To::kParameter, "rate", 0.5f});
  });
  EXPECT_EQ(Lines(MovedByMenu(session, 3, {Kind::kParameter, 3, "rate"})),
            (std::vector<juce::String>{"(No other track has an output that can move it)"}));
  EXPECT_EQ(Lines(MovedByMenu(session, 4, {Kind::kParameter, 4, "rate"})),
            (std::vector<juce::String>{"Sweep 1, +50% *"}));
  session.Edit("no movers", [](auto& song) {
    project::SetMover(song, 3, false);
    project::SetMover(song, 4, false);
  });
  EXPECT_EQ(Lines(MovedByMenu(session, 1, kVolume)),
            (std::vector<juce::String>{"(First have a track move others, in its \"To\" menu)"}));
}

TEST_F(TargetTest, KnowsAllThatATrackMoves) {
  SetMovedBy(session, 1, kVolume, 3, 0, 0.5f);
  SetMovedBy(session, 1, kCutoff, 3, 1, 0.25f);
  SetMovedBy(session, 1, kDecay, 3, 0, -0.5f);
  SetMovedBy(session, 1, kDecay, 4, 0, -0.5f);
  SetMovedBy(session, 2, kPan, 3, 0, 1.0f);
  const Target most{Kind::kParameter, 8, "most"};
  SetMovedBy(session, engine::kMix, most, 3, 0, 1.0f);
  SetMovedBy(session, engine::kMix, kVolume, 3, 0, 0.5f);
  EXPECT_EQ(MovedBy(session, engine::kMix, kVolume), "Sweep 1 +33.0 dB");
  EXPECT_EQ(MovedFrom(session.song(), 3), (std::vector<Moved>{{1, kVolume, 0, 0.5f},
                                                              {1, kCutoff, 1, 0.25f},
                                                              {1, kDecay, 0, -0.5f},
                                                              {2, kPan, 0, 1.0f},
                                                              {engine::kMix, kVolume, 0, 0.5f},
                                                              {engine::kMix, most, 0, 1.0f}}));
  EXPECT_EQ(MovedFrom(session.song(), 4), (std::vector<Moved>{{1, kDecay, 0, -0.5f}}));
  const auto menu = DepthMenu(session, 3, {1, kDecay, 0, -0.5f});
  EXPECT_EQ(Lines(menu)[0], "Off");
  int ticked = 0;
  for (juce::PopupMenu::MenuItemIterator each(menu); each.next();)
    if (each.getItem().isTicked) {
      ++ticked;
      EXPECT_EQ(each.getItem().text, "-50%");
    }
  EXPECT_EQ(ticked, 1);
}

TEST_F(TargetTest, MovesNothingInAnotherInstrument) {
  session.Edit("no effect", [](auto& song) { song.tracks[0].effects.clear(); });
  SetMovedBy(session, 1, kDecay, 3, 0, 0.5f);
  SetMovedBy(session, 1, {Kind::kParameter, 77, "x"}, 3, 0, 0.5f);
  SetMovedBy(session, 77, kVolume, 3, 0, 0.5f);
  EXPECT_EQ(session.undoes(), "no effect");
}

}  // namespace
}  // namespace studio
