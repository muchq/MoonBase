#include "domains/media/libs/audio/testing/editor_test.h"

#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

#include "domains/media/apps/moono/art.h"
#include "domains/media/libs/audio/ui/controls.h"
#include "domains/media/libs/audio/ui/look.h"
#include "domains/media/libs/audio/ui/preset_bar.h"

namespace moono {
namespace {

namespace look = audio::look;
using audio::PresetBar;

using audio::testing::EditorTest;

TEST_F(EditorTest, TheSceneFollowsTheSound) {
  auto& scene = Find("scene");
  for (const char* id : {"filter_type", "filter_slope", "cutoff", "resonance", "attack", "decay",
                         "sustain", "release"}) {
    const auto before = Picture(scene);
    auto& parameter = Parameter(id);
    parameter.setValueNotifyingHost(parameter.getValue() > 0.5f ? 0.1f : 0.9f);
    EXPECT_FALSE(Same(before, Picture(scene))) << id;
  }
  // The control: a picture of the same settings is the same picture.
  EXPECT_TRUE(Same(Picture(scene), Picture(scene)));
}

// Records what a component asks to repaint, which one off screen drops.
struct RepaintRecorder final : juce::CachedComponentImage {
  using Areas = juce::RectangleList<int>;
  RepaintRecorder(juce::Rectangle<int> all, std::shared_ptr<Areas> areas)
      : all_(all), areas_(std::move(areas)) {}
  void paint(juce::Graphics&) override {}
  bool invalidateAll() override { return invalidate(all_); }
  bool invalidate(const juce::Rectangle<int>& area) override {
    areas_->add(area);
    return true;
  }
  void releaseResources() override {}
  const juce::Rectangle<int> all_;
  const std::shared_ptr<Areas> areas_;  // Closing the editor repaints after the test body ends.
};

TEST_F(EditorTest, TheSceneRepaintsWhenTheSoundChanges) {
  auto& scene = Find("scene");
  Picture(scene);
  const auto repaints = std::make_shared<RepaintRecorder::Areas>();
  scene.setCachedComponentImage(
      new RepaintRecorder(scene.getLocalBounds(), repaints));  // Takes ownership.
  const auto run_timers = [&] {
    for (int i = 0; i < 20 && repaints->isEmpty(); ++i) {
      juce::Thread::sleep(20);
      juce::Timer::callPendingTimersSynchronously();
    }
  };
  repaints->clear();  // Attaching it counts as one.
  run_timers();
  EXPECT_TRUE(repaints->isEmpty());
  for (const char* id : {"cutoff", "sustain"}) {
    repaints->clear();
    Parameter(id).setValueNotifyingHost(0.1f);
    run_timers();
    EXPECT_EQ(repaints->getBounds(), scene.getLocalBounds()) << id;
  }
}

TEST_F(EditorTest, TheMoonRepaintsOnlyItsOrbit) {
  auto& scene = Find("scene");
  Parameter("rate").setValueNotifyingHost(1.0f);  // 20 Hz.
  plugin->prepareToPlay(48000, 200);
  const auto run_timers_until_repainted = [&](const RepaintRecorder::Areas& repaints) {
    for (int i = 0; i < 100 && repaints.isEmpty(); ++i) {
      juce::Thread::sleep(10);
      juce::Timer::callPendingTimersSynchronously();
    }
  };
  // The new rate repaints everything, once.
  const auto settled = std::make_shared<RepaintRecorder::Areas>();
  scene.setCachedComponentImage(new RepaintRecorder(scene.getLocalBounds(), settled));
  settled->clear();
  run_timers_until_repainted(*settled);
  scene.setCachedComponentImage(nullptr);
  auto before = Picture(scene, 2.0f);
  for (int step = 0; step < 12; ++step) {  // Once round.
    const auto repaints = std::make_shared<RepaintRecorder::Areas>();
    scene.setCachedComponentImage(new RepaintRecorder(scene.getLocalBounds(), repaints));
    repaints->clear();
    juce::AudioBuffer<float> audio(2, 200);
    juce::MidiBuffer midi;
    plugin->processBlock(audio, midi);
    run_timers_until_repainted(*repaints);
    const auto area = repaints->getBounds();
    EXPECT_FALSE(area.isEmpty());
    EXPECT_LT(area.getWidth() * area.getHeight(), 152 * 104);
    scene.setCachedComponentImage(nullptr);

    // Nothing outside it needed painting.
    const auto after = Picture(scene, 2.0f);
    for (int y = 0; y < after.getHeight(); ++y)
      for (int x = 0; x < after.getWidth(); ++x)
        if (!area.contains(x / 2, y / 2)) {
          ASSERT_EQ(before.getPixelAt(x, y), after.getPixelAt(x, y)) << x << " " << y;
        }
    before = after;
  }
}

TEST_F(EditorTest, ClosingWhileThePluginRunsIsSafe) {
  Close();
  Parameter("cutoff").setValueNotifyingHost(0.1f);
  editor.reset(plugin->createEditorAndMakeActive());
  EXPECT_NEAR(Find<juce::Slider>("cutoff").getValue(), Parameter("cutoff").convertFrom0to1(0.1f),
              0.01);
}

// The bar at the top, with a folder of its own to save in.
class PresetBarTest : public EditorTest {
 protected:
  PresetBarTest() { Reopen(home.getFullPathName()); }
  ~PresetBarTest() override {
    Close();
    setenv("HOME", "/nonexistent", 1);
    home.deleteRecursively();
  }

  void Reopen(const juce::String& at) {
    Close();
    setenv("HOME", at.toRawUTF8(), 1);
    plugin.reset(createPluginFilter());
    editor.reset(plugin->createEditorAndMakeActive());
  }

  juce::String Name() const { return Find<juce::Button>("preset name").getButtonText(); }
  juce::String Hint() const { return Find<juce::Label>("hint").getText(); }
  void Press(const char* key) { Find<juce::Button>(juce::String("preset ") + key).onClick(); }
  void Type(const juce::String& name) {
    auto& typed = Find<juce::TextEditor>("preset typed");
    typed.setText(name);
    typed.onReturnKey();
  }
  bool Typing() const {
    for (auto* component : Descendants())
      if (component->getComponentID() == "preset typed") return true;
    return false;
  }
  // The menu's lines, with what each is ticked or able to do.
  std::vector<juce::PopupMenu::Item> Menu() const {
    return Items(Find<PresetBar>("presets").Menu());
  }
  juce::PopupMenu::Item Line(const juce::String& text) const {
    for (const auto& item : Menu())
      if (item.text == text && !item.isSectionHeader) return item;
    throw std::runtime_error("no line " + text.toStdString());
  }

  const juce::File home =
      juce::File(::testing::TempDir()).getNonexistentChildFile("home", "", false);
};

TEST_F(PresetBarTest, SteppingChangesTheSoundAndTheName) {
  EXPECT_EQ(Name(), "Init");
  const float before = Value("cutoff");
  Press("on");
  EXPECT_NE(Name(), "Init");
  EXPECT_NE(Value("cutoff"), before);
  Press("back");
  EXPECT_EQ(Name(), "Init");
  EXPECT_EQ(Value("cutoff"), before);
}

TEST_F(PresetBarTest, TheMenuLoadsAndTicksThem) {
  EXPECT_TRUE(Line("Init").isTicked);
  Line("Flute").action();
  EXPECT_EQ(Name(), "Flute");
  EXPECT_TRUE(Line("Flute").isTicked);
  EXPECT_FALSE(Line("Init").isTicked);
}

// JUCE runs a menu's action a moment after the click.
TEST_F(PresetBarTest, ClosingTheWindowDropsWhatTheMenuWasAboutToDo) {
  Press("save");
  Type("Mine");
  const float before = Value("cutoff");
  std::vector<std::function<void()>> actions;
  for (const char* line : {"Flute", "Save as...", "Rename...", "Delete"})
    actions.push_back(Line(line).action);
  Close();
  for (const auto& action : actions) action();
  EXPECT_EQ(Value("cutoff"), before);
  EXPECT_EQ(home.findChildFiles(juce::File::findFiles, true, "Mine.moono")[0]
                .getParentDirectory()
                .getFileName(),
            "Presets");
}

TEST_F(PresetBarTest, SavingAFactorySoundAsksForAName) {
  Parameter("cutoff").setValueNotifyingHost(0.9f);
  Press("save");
  ASSERT_TRUE(Typing());
  Type("Mine");
  EXPECT_FALSE(Typing());
  EXPECT_EQ(Name(), "Mine");
  EXPECT_TRUE(Line("Mine").isTicked);
  // From then on it saves over that.
  Parameter("cutoff").setValueNotifyingHost(0.2f);
  Press("save");
  EXPECT_FALSE(Typing());
  Press("back");
  Press("on");
  EXPECT_EQ(Name(), "Mine");
  EXPECT_NEAR(Parameter("cutoff").getValue(), 0.2f, 1e-4f);
}

// A file copied in can have a name that typing one wouldn't give.
TEST_F(PresetBarTest, SavingACopiedPresetChangesThatFileOnly) {
  Press("save");
  Type("Bass warm");
  const auto mine = home.findChildFiles(juce::File::findFiles, true, "Bass warm.moono");
  ASSERT_EQ(mine.size(), 1);
  const auto original = mine[0].loadFileAsString();
  for (const auto& name : {juce::String("Bass, warm"), juce::String(".Bass warm"),
                           juce::String("Bass warm "), juce::String::repeatedString("long", 20)}) {
    const auto copy = mine[0].getSiblingFile(name + ".moono");
    ASSERT_TRUE(mine[0].copyFileTo(copy));
    Line(name).action();
    ASSERT_EQ(Name(), name);
    Parameter("cutoff").setValueNotifyingHost(0.2f);
    Press("save");
    EXPECT_FALSE(Typing());
    EXPECT_EQ(Name(), name);
    EXPECT_NE(copy.loadFileAsString(), original) << name;
    EXPECT_EQ(mine[0].loadFileAsString(), original) << name;
    EXPECT_TRUE(copy.deleteFile());
    EXPECT_EQ(mine[0].getParentDirectory().getNumberOfChildFiles(juce::File::findFiles), 1) << name;
  }
}

TEST_F(PresetBarTest, ATakenNameNeedsReturnTwice) {
  Press("save");
  Type("Mine");
  Press("on");
  Press("save");
  Type("Mine");
  EXPECT_TRUE(Typing());
  EXPECT_TRUE(Hint().contains("again to replace"));
  Type("Other");  // A new name starts over.
  EXPECT_EQ(Name(), "Other");
  Line("Save as...").action();
  Type("Mine");
  EXPECT_TRUE(Typing());
  Type("Mine");
  EXPECT_FALSE(Typing());
  EXPECT_EQ(Name(), "Mine");
}

TEST_F(PresetBarTest, EscapeLeavesTheNameAlone) {
  Press("save");
  Find<juce::TextEditor>("preset typed").onEscapeKey();
  EXPECT_FALSE(Typing());
  EXPECT_TRUE(Find("preset name").isVisible());
  EXPECT_EQ(Name(), "Init");
}

TEST_F(PresetBarTest, OnlyYourOwnCanBeRenamedOrDeleted) {
  EXPECT_FALSE(Line("Rename...").isEnabled);
  EXPECT_FALSE(Line("Delete").isEnabled);
  Press("save");
  Type("Mine");
  Line("Rename...").action();
  Type("Better");
  EXPECT_EQ(Name(), "Better");
  Line("Delete").action();
  EXPECT_EQ(Name(), "Untitled");
  EXPECT_TRUE(Hint().contains("Deleted folder"));
}

TEST_F(PresetBarTest, ItSaysWhenASaveFails) {
  const auto file = home.getChildFile("in the way");
  ASSERT_TRUE(file.create());
  Reopen(file.getFullPathName());
  Press("save");
  Type("Mine");
  EXPECT_TRUE(Hint().startsWith("Couldn't save"));
  EXPECT_TRUE(Typing());
}

TEST_F(PresetBarTest, AnEditedSoundSaysSo) {
  Parameter("cutoff").setValueNotifyingHost(0.9f);
  Find<PresetBar>("presets").timerCallback();
  EXPECT_EQ(Name(), juce::String(juce::CharPointer_UTF8("Init \u00b7 edited")));
}

TEST_F(PresetBarTest, TheNameOpensTheMenuInsideTheWindow) {
  if (juce::Desktop::getInstance().getDisplays().getPrimaryDisplay() == nullptr)
    GTEST_SKIP() << "JUCE needs a screen to place a menu: run this under xvfb-run";
  const auto count = editor->getNumChildComponents();
  Press("name");
  ASSERT_EQ(editor->getNumChildComponents(), count + 1);
  const auto menu = editor->getChildComponent(count)->getBounds();
  EXPECT_TRUE(editor->getLocalBounds().contains(menu)) << menu.toString();
  if (const char* const dir = std::getenv("TEST_UNDECLARED_OUTPUTS_DIR")) {
    juce::FileOutputStream out(juce::File(dir).getChildFile("presets.png"));
    EXPECT_TRUE(juce::PNGImageFormat().writeImageToStream(Picture(*editor, 2.0f), out));
  }
  juce::PopupMenu::dismissAllActiveMenus();
}

// The visual language, as README.md states it.

TEST_F(EditorTest, BothRowsFillTheWidth) {
  for (const char* last : {"rate", "level"}) {
    auto& card = *Find(last).getParentComponent()->getParentComponent();
    EXPECT_EQ(card.getRight(), editor->getWidth() - 2 * look::kGrid) << last;
  }
}

TEST_F(EditorTest, WhatThePlayerSetIsBlue) {
  for (const char* id : {"glide", "sub_level", "filter_key_track", "filter_drive", "rate", "attack",
                         "decay", "sustain", "release"}) {
    auto& knob = Find(id);
    Parameter(id).setValueNotifyingHost(0.0f);
    EXPECT_EQ(Pixels(Picture(knob), look::kBlue), 0) << id;
    Parameter(id).setValueNotifyingHost(1.0f);
    EXPECT_GT(Pixels(Picture(knob), look::kBlue), 100) << id;
  }
  for (const auto& [parameter, names] :
       {std::pair{"wave", juce::StringArray{"Saw", "Pulse", "Triangle"}},
        {"sub_octave", {"-1 oct", "-2 oct"}},
        {"glide_mode", {"Legato", "Always"}}}) {
    for (const auto& name : names) {
      auto& button = Choice(parameter, name);
      button.setToggleState(true, juce::sendNotificationSync);
      EXPECT_GT(Pixels(Picture(button), look::kBlue), 10) << parameter << name;
      Choice(parameter, names[name == names[0] ? 1 : 0])
          .setToggleState(true, juce::sendNotificationSync);
      EXPECT_EQ(Pixels(Picture(button), look::kBlue), 0) << parameter << name;
    }
  }
}

TEST_F(EditorTest, ARoutedKnobShowsHowFarEachSourceMovesIt) {
  Choice("wave", "Pulse").setToggleState(true, juce::sendNotificationSync);
  for (const auto& [source, colour] :
       {std::pair{"lfo_", kLfoColour}, {"envelope_", kEnvelopeColour}}) {
    for (const juce::String id : {"tune", "width", "cutoff", "resonance", "level", "sub_level"}) {
      Parameter(id).setValueNotifyingHost(0.5f);
      auto& column = *Find(id).getParentComponent();
      auto& depth = Parameter(source + id);
      const auto shown = [&](float along) {
        depth.setValueNotifyingHost(along);
        return Pixels(Picture(column, 2.0f), colour);
      };
      EXPECT_EQ(shown(0.5f), 0) << source << id;
      const int little = shown(0.65f);
      EXPECT_GT(little, 0) << source << id;
      EXPECT_GT(shown(0.9f), little + 50) << source << id;
      EXPECT_GT(shown(0.1f), little + 50) << source << id;  // The other way.
      depth.setValueNotifyingHost(0.5f);
    }
  }
}

TEST_F(EditorTest, DroppingASourceOnAKnobRoutesIt) {
  DragSource("LFO", Find("cutoff"));
  DragSource("LFO", Find("resonance"));
  DragSource("Envelope", Find("tune"));
  EXPECT_GT(Value("lfo_cutoff"), 0.5f);
  EXPECT_GT(Value("lfo_resonance"), 0.1f);
  EXPECT_GT(Value("envelope_tune"), 1.0f);
  EXPECT_EQ(Value("envelope_resonance"), 0.0f);
}

TEST_F(EditorTest, ANewRouteStartsAtAPlayableDepth) {
  for (auto* parameter : plugin->getParameters()) {
    auto& ranged = dynamic_cast<juce::RangedAudioParameter&>(*parameter);
    if (dynamic_cast<audio::DepthDial*>(&Find(ranged.getParameterID())) != nullptr)
      ranged.setValueNotifyingHost(0.5f);
  }
  for (const char* id : {"tune", "width", "cutoff", "resonance", "level", "sub_level"}) {
    DragSource("LFO", Find(id));
    DragSource("Envelope", Find(id));
  }
  const auto reads = [&](const char* id) {
    return Parameter(id).getCurrentValueAsText().toStdString();
  };
  EXPECT_EQ(reads("lfo_tune"), "+0.15 st");  // A light vibrato.
  EXPECT_EQ(reads("lfo_width"), "+20%");
  EXPECT_EQ(reads("lfo_cutoff"), "+1.00 oct");
  EXPECT_EQ(reads("lfo_resonance"), "+20%");
  EXPECT_EQ(reads("lfo_level"), "+3.00 dB");
  EXPECT_EQ(reads("envelope_tune"), "+12.00 st");
  EXPECT_EQ(reads("envelope_width"), "+25%");
  EXPECT_EQ(reads("envelope_cutoff"), "+2.00 oct");
  EXPECT_EQ(reads("envelope_resonance"), "+30%");
  EXPECT_EQ(reads("envelope_level"), "+3.00 dB");
  EXPECT_EQ(reads("lfo_sub_level"), "+20%");
  EXPECT_EQ(reads("envelope_sub_level"), "+50%");
}

TEST_F(EditorTest, ADropdownShowsItsChoiceInBlue) {
  for (const char* id : {"sub_shape", "filter_type", "filter_slope", "shape"}) {
    auto& choice = dynamic_cast<juce::AudioParameterChoice&>(Parameter(id));
    auto& key = Find(juce::String(id) + " menu");
    std::vector<juce::Image> pictures;
    for (int i = 0; i < choice.choices.size(); ++i) {
      choice = i;
      pictures.push_back(Picture(key));
      EXPECT_GT(Pixels(pictures.back(), look::kBlue), 10) << id << " " << i;
      for (int before = 0; before < i; ++before)
        EXPECT_FALSE(Same(pictures[static_cast<size_t>(before)], pictures.back()))
            << id << " " << before << " and " << i;
    }
  }
}

TEST_F(EditorTest, ADropdownOpensItsMenuInsideTheWindow) {
  if (juce::Desktop::getInstance().getDisplays().getPrimaryDisplay() == nullptr)
    GTEST_SKIP() << "JUCE needs a screen to place a menu: run this under xvfb-run";
  for (const char* id : {"sub_shape", "filter_type", "filter_slope", "shape"}) {
    Close();  // With the last menu.
    editor.reset(plugin->createEditorAndMakeActive());
    const auto count = editor->getNumChildComponents();
    Find<juce::Button>(juce::String(id) + " menu").onClick();
    ASSERT_EQ(editor->getNumChildComponents(), count + 1) << id;
    const auto menu = editor->getChildComponent(count)->getBounds();
    EXPECT_TRUE(editor->getLocalBounds().contains(menu)) << id << " " << menu.toString();
    if (const char* const dir = std::getenv("TEST_UNDECLARED_OUTPUTS_DIR")) {
      juce::FileOutputStream out(juce::File(dir).getChildFile(juce::String(id) + ".png"));
      EXPECT_TRUE(juce::PNGImageFormat().writeImageToStream(Picture(*editor, 2.0f), out));
    }
    juce::PopupMenu::dismissAllActiveMenus();
  }
}

// How far the least gray pixel is from gray, out of 255.
int Colourfulness(const juce::Image& image) {
  int most = 0;
  for (int y = 0; y < image.getHeight(); ++y) {
    for (int x = 0; x < image.getWidth(); ++x) {
      const auto c = juce::Colours::white.overlaidWith(image.getPixelAt(x, y));
      const auto [low, high] = std::minmax({c.getRed(), c.getGreen(), c.getBlue()});
      most = std::max(most, high - low);
    }
  }
  return most;
}

TEST_F(EditorTest, WidthSaysWhenItDoesNothing) {
  auto& column = *Find("width").getParentComponent();
  const auto vivid = [&] {
    const auto image = Picture(column, 2.0f);
    return std::pair(Pixels(image, look::kBlue), Pixels(image, kLfoColour));
  };
  for (const char* wave : {"Saw", "Triangle"}) {
    Choice("wave", wave).setToggleState(true, juce::sendNotificationSync);
    const auto idle = Picture(column);
    EXPECT_LT(Colourfulness(idle), 40) << wave;
    Parameter("width").setValueNotifyingHost(0.9f);  // It can still be set.
    EXPECT_FALSE(Same(idle, Picture(column))) << wave;
    Parameter("width").setValueNotifyingHost(0.4f);
  }
  const float depth = Value("lfo_width");
  Choice("wave", "Pulse").setToggleState(true, juce::sendNotificationSync);
  EXPECT_GT(vivid().first, 100);
  EXPECT_GT(vivid().second, 100);
  EXPECT_EQ(Value("lfo_width"), depth);
}

TEST_F(EditorTest, HoveringASourceShowsWhereItCanGo) {
  auto& handle = Find("Envelope source");
  const auto changed = [&] {
    std::vector<juce::Image> before;
    const std::vector<juce::String> ids = {"tune",  "width", "cutoff", "resonance", "level",
                                           "glide", "rate",  "attack", "sub_level"};
    for (const auto& id : ids) before.push_back(Picture(*Find(id).getParentComponent()));
    handle.mouseEnter(Mouse(handle, {4.0f, 4.0f}));
    juce::StringArray lit;
    for (size_t i = 0; i < ids.size(); ++i)
      if (!Same(before[i], Picture(*Find(ids[i]).getParentComponent()))) lit.add(ids[i]);
    handle.mouseExit(Mouse(handle, {4.0f, 4.0f}));
    for (size_t i = 0; i < ids.size(); ++i)
      EXPECT_TRUE(Same(before[i], Picture(*Find(ids[i]).getParentComponent()))) << ids[i];
    return lit.joinIntoString(" ").toStdString();
  };
  EXPECT_EQ(changed(), "tune width cutoff resonance level sub_level");
}

TEST_F(EditorTest, TheHintExplainsRouting) {
  const auto hint = [&] { return Find<juce::Label>("hint").getText(); };
  const auto resting = hint();
  EXPECT_TRUE(resting.contains("LFO") && resting.contains("Envelope")) << resting;
  DragSource("LFO", Find("tune"));
  const juce::String route = juce::CharPointer_UTF8("LFO \u2192 Tune \u00b7 +0.15 st");
  EXPECT_TRUE(hint().startsWith(route)) << hint();
  EXPECT_TRUE(hint().contains("double-click to remove")) << hint();

  auto& mark = Find("envelope_cutoff");
  const auto at = Mouse(mark, {4.0f, 4.0f});
  auto& column = *mark.getParentComponent();  // It listens to its marks.
  column.mouseEnter(at);
  EXPECT_TRUE(hint().startsWith(juce::CharPointer_UTF8("Envelope \u2192 Cutoff"))) << hint();
  column.mouseExit(at);
  EXPECT_EQ(hint(), resting);
}

TEST_F(EditorTest, AMarkShowsWhichWayItMoves) {
  for (const char* id : {"lfo_cutoff", "envelope_cutoff"}) {
    auto& mark = Find(id);
    Parameter(id).setValueNotifyingHost(0.7f);
    const auto up = Picture(mark);
    Parameter(id).setValueNotifyingHost(0.3f);
    EXPECT_FALSE(Same(up, Picture(mark))) << id;
  }
}

TEST_F(EditorTest, AMarkIsEasyToHit) {
  for (const char* id : {"lfo_cutoff", "envelope_cutoff"})
    EXPECT_GE(Find(id).getWidth() * Find(id).getHeight(), 16 * 48) << id;
}

// What a new player should be able to do without the README.
TEST_F(EditorTest, AddingInvertingAndRemovingVibratoLeavesPwmAlone) {
  Choice("wave", "Pulse").setToggleState(true, juce::sendNotificationSync);
  const float pwm = Value("lfo_width");
  EXPECT_GT(pwm, 0.1f);
  DragSource("LFO", Find("tune"));
  auto& vibrato = Find<juce::Slider>("lfo_tune");
  vibrato.setValue(-vibrato.getValue(), juce::sendNotificationSync);
  EXPECT_NEAR(Value("lfo_tune"), -0.15f, 1e-3f);
  vibrato.mouseDoubleClick(Mouse(vibrato, {8.0f, 48.0f}));
  EXPECT_EQ(Value("lfo_tune"), 0.0f);

  juce::MemoryBlock session;
  plugin->getStateInformation(session);
  Close();
  plugin.reset(createPluginFilter());
  plugin->setStateInformation(session.getData(), static_cast<int>(session.getSize()));
  EXPECT_EQ(Parameter("wave").getCurrentValueAsText(), "Pulse");
  EXPECT_NEAR(Value("lfo_width"), pwm, 1e-4f);
  EXPECT_EQ(Value("lfo_tune"), 0.0f);
}

TEST_F(EditorTest, DroppingASourceAgainKeepsItsDepth) {
  Parameter("lfo_cutoff").setValueNotifyingHost(0.2f);
  const float before = Value("lfo_cutoff");
  DragSource("LFO", Find("cutoff"));
  EXPECT_EQ(Value("lfo_cutoff"), before);
}

TEST_F(EditorTest, DroppingASourceElsewhereDoesNothing) {
  juce::MemoryBlock before, after;
  plugin->getStateInformation(before);
  for (const char* id : {"attack", "glide", "scene", "wave Saw"}) DragSource("LFO", Find(id));
  plugin->getStateInformation(after);
  EXPECT_EQ(before, after);
}

TEST_F(EditorTest, AKnobLightsUpWhileASourceIsOverIt) {
  auto& handle = Find("LFO source");
  auto& column = *Find("resonance").getParentComponent();
  const auto over =
      Mouse(handle, handle.getLocalPoint(&column, juce::Point<int>(44, 52)).toFloat());
  const auto lit = [&] { return Pixels(Picture(column), kLfoColour); };
  EXPECT_EQ(lit(), 0);
  handle.mouseDrag(over);
  EXPECT_GT(lit(), 100);
  handle.mouseDrag(Mouse(handle, {4.0f, 4.0f}));
  EXPECT_EQ(lit(), 0);  // Faint again, as somewhere it could go.
}

TEST_F(EditorTest, TheMoonFollowsTheLfo) {
  auto& scene = Find("scene");
  Parameter("rate").setValueNotifyingHost(1.0f);  // 20 Hz.
  plugin->prepareToPlay(48000, 600);
  const auto play = [&] {
    juce::AudioBuffer<float> audio(2, 600);  // A quarter turn.
    juce::MidiBuffer midi;
    plugin->processBlock(audio, midi);
  };
  const auto start = Picture(scene);
  for (int quarter = 1; quarter <= 3; ++quarter) {
    play();
    EXPECT_FALSE(Same(start, Picture(scene))) << quarter;
  }
}

TEST_F(EditorTest, TheMoonStaysBelowTheTopEdge) {
  auto& scene = Find("scene");
  Parameter("resonance").setValueNotifyingHost(1.0f);
  Parameter("rate").setValueNotifyingHost(1.0f);  // 20 Hz.
  plugin->prepareToPlay(48000, 100);
  const auto start = Picture(scene);
  for (int step = 0; step < 24; ++step) {  // Once round.
    juce::AudioBuffer<float> audio(2, 100);
    juce::MidiBuffer midi;
    plugin->processBlock(audio, midi);
    const auto image = Picture(scene);
    for (int x = 0; x < image.getWidth(); ++x)
      ASSERT_EQ(image.getPixelAt(x, 0), start.getPixelAt(x, 0)) << "step " << step << " x " << x;
  }
}

// The planet, found by where it takes the mouse and held by mouse events.
class PlanetTest : public EditorTest {
 protected:
  juce::Point<float> Planet() const {
    double x_sum = 0, y_sum = 0;
    int count = 0;
    for (int y = 0; y < scene.getHeight(); ++y)
      for (int x = 0; x < scene.getWidth(); ++x) {
        if (!scene.hitTest(x, y)) continue;
        x_sum += x;
        y_sum += y;
        ++count;
      }
    return {static_cast<float>(x_sum / count), static_cast<float>(y_sum / count)};
  }

  void Drag(juce::Point<float> from, juce::Point<float> to) {
    scene.mouseDown(Mouse(scene, from));
    scene.mouseDrag(Mouse(scene, from + (to - from) * 0.5f));
    scene.mouseDrag(Mouse(scene, to));
    scene.mouseUp(Mouse(scene, to));
  }

  juce::Component& scene = Find("scene");
  juce::RangedAudioParameter& cutoff = Parameter("cutoff");
  juce::RangedAudioParameter& resonance = Parameter("resonance");
};

TEST_F(PlanetTest, FollowsTheMouseAndSetsTheFilter) {
  resonance.setValueNotifyingHost(0.6f);
  const auto start = Planet();
  const float cutoff_before = cutoff.getValue();
  Drag(start, start + juce::Point<float>(-200.0f, -8.0f));
  EXPECT_NEAR(Planet().x, start.x - 200.0f, 1.0f);
  EXPECT_NEAR(Planet().y, start.y - 8.0f, 1.0f);
  EXPECT_LT(cutoff.getValue(), cutoff_before);
  EXPECT_GT(resonance.getValue(), 0.6f);
  EXPECT_NEAR(Find<juce::Slider>("cutoff").getValue(), cutoff.convertFrom0to1(cutoff.getValue()),
              0.1);
}

TEST_F(PlanetTest, PickedUpOffCentreItDoesNotJump) {
  resonance.setValueNotifyingHost(0.6f);
  const auto start = Planet();
  const auto edge = start + juce::Point<float>(15.0f, 10.0f);
  Drag(edge, edge);
  EXPECT_NEAR(Planet().x, start.x, 0.5f);
  EXPECT_NEAR(Planet().y, start.y, 0.5f);
}

TEST_F(PlanetTest, StopsAtTheEndsOfTheRange) {
  resonance.setValueNotifyingHost(0.6f);
  Drag(Planet(), {5000.0f, -5000.0f});
  EXPECT_NEAR(cutoff.getValue(), 1.0f, 1e-3f);
  EXPECT_NEAR(resonance.getValue(), 1.0f, 1e-3f);
  Drag(Planet(), {-5000.0f, 5000.0f});
  EXPECT_NEAR(cutoff.getValue(), 0.0f, 1e-3f);
  EXPECT_NEAR(resonance.getValue(), 0.0f, 1e-3f);
}

TEST_F(PlanetTest, OnlyThePlanetTakesTheMouse) {
  const auto planet = Planet().roundToInt();
  EXPECT_TRUE(scene.hitTest(planet.x, planet.y));
  for (int distance : {-100, 100}) EXPECT_FALSE(scene.hitTest(planet.x + distance, planet.y));
  EXPECT_FALSE(scene.hitTest(planet.x, scene.getHeight() - 1));
}

TEST_F(PlanetTest, DoubleClickResetsTheFilter) {
  cutoff.setValueNotifyingHost(0.9f);
  resonance.setValueNotifyingHost(0.9f);
  scene.mouseDoubleClick(Mouse(scene, Planet()));
  EXPECT_NEAR(cutoff.getValue(), cutoff.getDefaultValue(), 1e-4f);
  EXPECT_NEAR(resonance.getValue(), resonance.getDefaultValue(), 1e-4f);
}

TEST_F(PlanetTest, ItIsDrawnWhereItTakesTheMouse) {
  Parameter("sustain").setValueNotifyingHost(1.0f);
  for (float x : {0.0f, 0.3f, 0.6f, 1.0f}) {
    for (float y : {0.0f, 1.0f}) {
      cutoff.setValueNotifyingHost(x);
      resonance.setValueNotifyingHost(y);
      // Only the planet is warm.
      const auto image = Picture(scene);
      const auto near = juce::Rectangle<float>(48.0f, 48.0f).withCentre(Planet());
      int inside = 0;
      for (int py = 0; py < image.getHeight(); ++py)
        for (int px = 0; px < image.getWidth(); ++px) {
          const auto pixel = image.getPixelAt(px, py);
          if (pixel.getAlpha() > 200 && pixel.getRed() > pixel.getBlue() + 60)
            inside += near.contains(static_cast<float>(px), static_cast<float>(py));
        }
      EXPECT_GT(inside, 100) << x << " " << y;
    }
  }
}

// What a host needs to write automation and one undo step.
TEST_F(PlanetTest, ADragIsOneGesturePerParameter) {
  struct Recorder final : juce::AudioProcessorParameter::Listener {
    void parameterValueChanged(int, float) override { log += 'v'; }
    void parameterGestureChanged(int, bool starting) override { log += starting ? '(' : ')'; }
    std::string log;
  };
  Recorder recorders[2];
  cutoff.addListener(&recorders[0]);
  resonance.addListener(&recorders[1]);
  const auto start = Planet();
  Drag(start, start + juce::Point<float>(40.0f, -20.0f));
  cutoff.removeListener(&recorders[0]);
  resonance.removeListener(&recorders[1]);
  for (const auto& recorder : recorders) EXPECT_EQ(recorder.log, "(vv)");
}

// Leaves pictures in the test's outputs, for a person to look at.
TEST_F(EditorTest, WritesPictures) {
  const char* const dir = std::getenv("TEST_UNDECLARED_OUTPUTS_DIR");
  if (dir == nullptr) GTEST_SKIP() << "not run by bazel";
  const auto write = [&](const char* name) {
    juce::FileOutputStream out(juce::File(dir).getChildFile(name));
    EXPECT_TRUE(juce::PNGImageFormat().writeImageToStream(Picture(*editor, 2.0f), out));
  };
  write("initial.png");
  for (const auto& [id, value] : {std::pair{"wave", 0.5f},
                                  {"sub_level", 0.6f},
                                  {"sub_octave", 1.0f},
                                  {"shape", 1.0f},
                                  {"envelope_sub_level", 0.3f},
                                  {"glide", 0.4f},
                                  {"glide_mode", 1.0f},
                                  {"filter_type", 0.667f},
                                  {"filter_slope", 0.5f},
                                  {"cutoff", 0.45f},
                                  {"resonance", 0.8f},
                                  {"filter_key_track", 0.5f},
                                  {"filter_drive", 0.4f},
                                  {"rate", 0.6f},
                                  {"attack", 0.6f},
                                  {"sustain", 0.9f},
                                  {"release", 0.7f},
                                  {"lfo_width", 0.85f},
                                  {"lfo_tune", 0.56f},
                                  {"lfo_cutoff", 0.7f},
                                  {"envelope_resonance", 0.25f},
                                  {"lfo_level", 0.4f}})
    Parameter(id).setValueNotifyingHost(value);
  DragSource("LFO", Find("tune"));  // Leaves its hint up.
  Find<PresetBar>("presets").timerCallback();
  write("routed.png");
}

}  // namespace
}  // namespace moono
