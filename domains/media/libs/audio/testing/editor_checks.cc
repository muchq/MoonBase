#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <new>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include "domains/media/libs/audio/plugin/plugin.h"
#include "domains/media/libs/audio/testing/editor_test.h"
#include "domains/media/libs/audio/ui/brand.h"
#include "domains/media/libs/audio/ui/controls.h"
#include "domains/media/libs/audio/ui/editor.h"
#include "domains/media/libs/audio/ui/look.h"
#include "domains/media/libs/audio/ui/preset_bar.h"
#include "domains/media/libs/audio/ui/product.h"
#include "domains/media/libs/audio/ui/sheet.h"

// What every editor has to do, whatever is on it.
namespace audio::testing {
namespace {

TEST_F(EditorTest, EveryParameterHasAControl) {
  for (auto* parameter : plugin->getParameters()) {
    const auto id = dynamic_cast<juce::RangedAudioParameter&>(*parameter).getParameterID();
    EXPECT_NO_THROW(Find(id)) << id;
  }
}

TEST_F(EditorTest, KnobsAndParametersFollowEachOther) {
  for (auto* parameter : plugin->getParameters()) {
    auto& ranged = dynamic_cast<juce::RangedAudioParameter&>(*parameter);
    if (dynamic_cast<juce::AudioParameterChoice*>(parameter) != nullptr) continue;
    auto& knob = Find<juce::Slider>(ranged.getParameterID());
    knob.setValue(knob.proportionOfLengthToValue(0.75), juce::sendNotificationSync);
    EXPECT_NEAR(ranged.getValue(), 0.75f, 0.001f) << ranged.getParameterID();
    ranged.setValueNotifyingHost(0.25f);
    EXPECT_NEAR(knob.valueToProportionOfLength(knob.getValue()), 0.25, 0.001)
        << ranged.getParameterID();
    EXPECT_EQ(knob.getTextFromValue(knob.getValue()), ranged.getCurrentValueAsText());
    EXPECT_TRUE(knob.isDoubleClickReturnEnabled());
    // A depth goes back to nothing, which unroutes it.
    const bool depth = dynamic_cast<DepthDial*>(&knob) != nullptr;
    EXPECT_NEAR(knob.valueToProportionOfLength(knob.getDoubleClickReturnValue()),
                depth ? 0.5 : ranged.getDefaultValue(), 0.001);
  }
}

TEST_F(EditorTest, ChoicesAndParametersFollowEachOther) {
  for (auto* parameter : plugin->getParameters()) {
    auto* choice = dynamic_cast<juce::AudioParameterChoice*>(parameter);
    if (choice == nullptr) continue;
    if (auto* dropdown = dynamic_cast<Dropdown*>(&Find(choice->getParameterID()))) {
      const auto ticked = [&] {
        juce::StringArray names;
        for (const auto& item : Items(dropdown->Menu()))
          if (item.isTicked) names.add(item.text);
        return names.joinIntoString(" ");
      };
      const auto items = Items(dropdown->Menu());
      ASSERT_EQ(static_cast<int>(items.size()), choice->choices.size());
      for (int i = 0; i < choice->choices.size(); ++i) {
        EXPECT_EQ(items[static_cast<size_t>(i)].text, choice->choices[i]);
        items[static_cast<size_t>(i)].action();
        EXPECT_EQ(choice->getIndex(), i);
        EXPECT_EQ(ticked(), choice->choices[i]);
      }
      *choice = 0;
      EXPECT_EQ(ticked(), choice->choices[0]);
      continue;
    }
    const auto on = [&] {
      juce::StringArray names;
      for (const auto& name : choice->choices)
        if (Choice(choice->getParameterID(), name).getToggleState()) names.add(name);
      return names.joinIntoString(" ");
    };
    for (const auto& name : choice->choices) {
      Choice(choice->getParameterID(), name).setToggleState(true, juce::sendNotificationSync);
      EXPECT_EQ(choice->getCurrentChoiceName(), name);
      EXPECT_EQ(on(), name);
    }
    for (int i = 0; i < choice->choices.size(); ++i) {
      *choice = i;
      EXPECT_EQ(on(), choice->choices[i]);
    }
  }
}

// So a screen reader says what is Off, too.
TEST_F(EditorTest, AChoicesButtonsSayWhatTheySet) {
  for (auto* parameter : plugin->getParameters()) {
    auto* choice = dynamic_cast<juce::AudioParameterChoice*>(parameter);
    if (choice == nullptr) continue;
    const auto& id = choice->getParameterID();
    if (dynamic_cast<Dropdown*>(&Find(id)) != nullptr) continue;
    for (const auto& name : choice->choices)
      EXPECT_EQ(Choice(id, name).getTitle(), choice->getName(32) + " " + name);
  }
}

// What a host needs to write automation and one undo step.
TEST_F(EditorTest, ADropdownsPickIsOneGesture) {
  struct Recorder final : juce::AudioProcessorParameter::Listener {
    void parameterValueChanged(int, float) override { log += 'v'; }
    void parameterGestureChanged(int, bool starting) override { log += starting ? '(' : ')'; }
    std::string log;
  };
  for (auto* component : Descendants()) {
    auto* dropdown = dynamic_cast<Dropdown*>(component);
    if (dropdown == nullptr) continue;
    const auto id = dropdown->getComponentID();
    // Opening the menu takes a screen, so this only sees that a click does something.
    EXPECT_NE(Find<juce::Button>(id + " menu").onClick, nullptr) << id;
    Recorder recorder;
    auto& parameter = Parameter(id);
    parameter.setValueNotifyingHost(0.0f);  // Not the last already.
    parameter.addListener(&recorder);
    Items(dropdown->Menu()).back().action();
    parameter.removeListener(&recorder);
    EXPECT_EQ(recorder.log, "(v)") << id;
  }
}

TEST_F(EditorTest, ADropdownShowsItsChoiceInBlue) {
  for (const auto& id : Dropdowns()) {
    auto& choice = dynamic_cast<juce::AudioParameterChoice&>(Parameter(id));
    auto& key = Find(id + " menu");
    std::vector<juce::Image> pictures;
    for (int i = 0; i < choice.choices.size(); ++i) {
      choice = i;
      pictures.push_back(Picture(key));
      EXPECT_GT(Pixels(pictures.back(), Theme().blue), 10) << id << " " << i;
      for (int before = 0; before < i; ++before)
        EXPECT_FALSE(Same(pictures[static_cast<size_t>(before)], pictures.back()))
            << id << " " << before << " and " << i;
    }
  }
}

TEST_F(EditorTest, ADropdownHasRoomForEachReading) {
  for (const auto& id : Dropdowns())
    for (const auto& name : Parameter(id).getAllValueStrings())
      EXPECT_LE(juce::GlyphArrangement::getStringWidth(juce::Font(look::Type()), name),
                static_cast<float>(Find(id).getWidth()))
          << id << " " << name;
}

TEST_F(EditorTest, AControlHasRoomForItsName) {
  for (auto* component : Descendants())
    if (const auto* control = dynamic_cast<Control*>(component))
      EXPECT_LE(juce::GlyphArrangement::getStringWidth(juce::Font(look::Type()), control->label()),
                static_cast<float>(control->getWidth()))
          << control->label();
}

TEST_F(EditorTest, ASyncedLfoHasNoUseForItsRate) {
  const auto ids = Dropdowns();
  if (std::ranges::find(ids, juce::String("sync")) == ids.end()) GTEST_SKIP() << "no LFO";
  auto& rate = *Find("rate").getParentComponent();
  Parameter("rate").setValueNotifyingHost(0.7f);
  const auto blue = [&] { return Pixels(Picture(rate), Theme().blue); };
  EXPECT_GT(blue(), 50);
  Parameter("sync").setValueNotifyingHost(0.5f);
  EXPECT_EQ(blue(), 0);
  Parameter("sync").setValueNotifyingHost(0.0f);
  EXPECT_GT(blue(), 50);
}

TEST_F(EditorTest, OneOscillatorHasNoUseForDetune) {
  const auto ids = Dropdowns();
  if (std::ranges::find(ids, juce::String("unison")) == ids.end()) GTEST_SKIP() << "no unison";
  auto& detune = *Find("detune").getParentComponent();
  Parameter("detune").setValueNotifyingHost(0.7f);
  const auto blue = [&] { return Pixels(Picture(detune), Theme().blue); };
  EXPECT_EQ(blue(), 0);
  Parameter("unison").setValueNotifyingHost(1.0f);
  EXPECT_GT(blue(), 50);
  Parameter("unison").setValueNotifyingHost(0.0f);
  EXPECT_EQ(blue(), 0);
}

TEST_F(EditorTest, ADropdownOpensItsMenuInsideTheWindow) {
  if (juce::Desktop::getInstance().getDisplays().getPrimaryDisplay() == nullptr)
    GTEST_SKIP() << "JUCE needs a screen to place a menu: run this under xvfb-run";
  for (const auto& id : Dropdowns()) {
    Close();  // With the last menu.
    editor.reset(plugin->createEditorAndMakeActive());
    const auto count = editor->getNumChildComponents();
    Find<juce::Button>(id + " menu").onClick();
    ASSERT_EQ(editor->getNumChildComponents(), count + 1) << id;
    const auto menu = editor->getChildComponent(count)->getBounds();
    EXPECT_TRUE(editor->getLocalBounds().contains(menu)) << id << " " << menu.toString();
    if (const char* const dir = std::getenv("TEST_UNDECLARED_OUTPUTS_DIR")) {
      juce::FileOutputStream out(juce::File(dir).getChildFile(id + ".png"));
      EXPECT_TRUE(juce::PNGImageFormat().writeImageToStream(Picture(*editor, 2.0f), out));
    }
    juce::PopupMenu::dismissAllActiveMenus();
  }
}

class TypingTest : public EditorTest {
 protected:
  struct Recorder final : juce::AudioProcessorParameter::Listener {
    void parameterValueChanged(int, float) override { log += 'v'; }
    void parameterGestureChanged(int, bool starting) override { log += starting ? '(' : ')'; }
    std::string log;
  };
  std::vector<Knob*> Knobs() const {
    std::vector<Knob*> knobs;
    for (auto* component : Descendants())
      if (auto* knob = dynamic_cast<Knob*>(component)) knobs.push_back(knob);
    return knobs;
  }
  static juce::MouseEvent OnReading(Knob& knob) {
    return Mouse(knob, knob.getLocalBounds().removeFromBottom(kTextRow).getCentre().toFloat());
  }
  // Twice each, as whoever listens to every click by then hears of the one that made it listen.
  static void Click(juce::Component& on, const juce::MouseEvent& event) {
    for (int i = 0; i < 2; ++i) on.mouseDown(event);
    for (int i = 0; i < 2; ++i) on.mouseUp(event);
  }
  // Clicks what a knob reads, which opens it to type in.
  juce::TextEditor& Open(Knob& knob) const {
    Click(knob, OnReading(knob));
    return Find<juce::TextEditor>(knob.id() + " typed");
  }
  bool IsOpen(Knob& knob) const {
    for (auto* child : knob.getChildren())
      if (child->getComponentID() == knob.id() + " typed") return true;
    return false;
  }
  // What a host sees of what `act` does.
  std::string Seen(Knob& knob, const std::function<void()>& act) {
    Recorder recorder;
    Parameter(knob.id()).addListener(&recorder);
    act();
    Parameter(knob.id()).removeListener(&recorder);
    return recorder.log;
  }
};

TEST_F(TypingTest, AReadingTakesANumber) {
  for (auto* knob : Knobs()) {
    auto& parameter = Parameter(knob->id());
    parameter.setValueNotifyingHost(0.8f);
    const auto wanted = parameter.getText(0.3f, 0);
    EXPECT_FALSE(IsOpen(*knob));
    const auto seen = Seen(*knob, [&] {
      auto& typed = Open(*knob);
      EXPECT_EQ(typed.getText(), parameter.getCurrentValueAsText());
      EXPECT_EQ(typed.getHighlightedText(), typed.getText()) << "Typing replaces it";
      typed.setText(wanted, juce::dontSendNotification);
      typed.onReturnKey();
    });
    EXPECT_EQ(seen, "(v)") << knob->id();
    EXPECT_EQ(parameter.getCurrentValueAsText(), wanted) << knob->id();
    EXPECT_FALSE(IsOpen(*knob));
  }
}

TEST_F(TypingTest, ABareNumberIsInTheUnitShown) {
  const auto unit = [](const juce::String& text) {
    return text.trimCharactersAtStart("+-.0123456789");
  };
  for (auto* knob : Knobs()) {
    auto& parameter = Parameter(knob->id());
    const auto wanted = parameter.getText(0.75f, 0);
    parameter.setValueNotifyingHost(0.8f);
    if (unit(wanted) != unit(parameter.getCurrentValueAsText())) continue;
    auto& typed = Open(*knob);
    typed.setText(wanted.dropLastCharacters(unit(wanted).length()), juce::dontSendNotification);
    typed.onReturnKey();
    EXPECT_EQ(parameter.getCurrentValueAsText(), wanted) << knob->id();
  }
}

// By automation, with it open.
TEST_F(TypingTest, WhatWasShownCountsEvenIfTheKnobMoves) {
  const auto unit = [](const juce::String& text) {
    return text.trimCharactersAtStart("+-.0123456789");
  };
  for (auto* knob : Knobs()) {
    auto& parameter = Parameter(knob->id());
    const auto after = [&](const juce::String& text) {
      parameter.setValueNotifyingHost(0.8f);
      auto& typed = Open(*knob);
      parameter.setValueNotifyingHost(0.4f);
      if (text.isNotEmpty()) typed.setText(text, juce::dontSendNotification);
      return Seen(*knob, [&] { typed.onFocusLost(); });
    };
    EXPECT_EQ(after({}), "") << "Nothing was typed: " << knob->id();
    parameter.setValueNotifyingHost(0.8f);
    const auto shown = parameter.getCurrentValueAsText(), wanted = parameter.getText(0.75f, 0);
    if (unit(wanted) != unit(shown)) continue;
    after(wanted.dropLastCharacters(unit(wanted).length()));
    EXPECT_EQ(parameter.getCurrentValueAsText(), wanted) << knob->id();
  }
}

// A click on it would be one elsewhere, and end the typing before it did anything.
TEST_F(TypingTest, ItHasNoMenu) { EXPECT_FALSE(Open(*Knobs().front()).isPopupMenuEnabled()); }

TEST_F(TypingTest, OnlyANumberCounts) {
  for (auto* knob : Knobs()) {
    const auto type = [&](const char* text, auto end) {
      return Seen(*knob, [&] {
        auto& typed = Open(*knob);
        if (text != nullptr) typed.setText(text, juce::dontSendNotification);
        end(typed);
        EXPECT_FALSE(IsOpen(*knob));
      });
    };
    const auto enter = [](auto& typed) { typed.onReturnKey(); };
    Parameter(knob->id()).setValueNotifyingHost(0.4f);
    EXPECT_EQ(type("", enter), "") << knob->id();
    EXPECT_EQ(type("loud", enter), "") << knob->id();
    EXPECT_EQ(type(nullptr, enter), "") << "Nothing was typed: " << knob->id();
    EXPECT_EQ(type("1", [](auto& typed) { typed.onEscapeKey(); }), "") << knob->id();
    // As far as the knob goes and no further.
    for (const char* text : {"-1000000", "1000000", "0"}) {
      type(text, enter);
      const float value = Parameter(knob->id()).getValue();
      EXPECT_TRUE(value >= 0.0f && value <= 1.0f) << knob->id() << " " << text;
    }
  }
}

TEST_F(TypingTest, AClickElsewhereIsAReturnToo) {
  for (auto* knob : Knobs()) {
    auto& parameter = Parameter(knob->id());
    parameter.setValueNotifyingHost(0.8f);
    const auto wanted = parameter.getText(0.3f, 0);
    auto& typed = Open(*knob);
    typed.setText(wanted, juce::dontSendNotification);
    Click(*knob, Mouse(typed, {2.0f, 2.0f}));
    EXPECT_TRUE(IsOpen(*knob)) << "That was to move the caret";
    Click(*knob, Mouse(*editor, {2.0f, 2.0f}));
    EXPECT_FALSE(IsOpen(*knob));
    EXPECT_EQ(parameter.getCurrentValueAsText(), wanted) << knob->id();
  }
}

// The host's keys may be playing notes.
TEST_F(TypingTest, OnlyWhatIsBeingTypedWantsTheKeys) {
  for (auto* knob : Knobs()) {
    EXPECT_FALSE(knob->getWantsKeyboardFocus());
    EXPECT_FALSE(Find(knob->id()).getWantsKeyboardFocus()) << knob->id();
    EXPECT_TRUE(Open(*knob).getWantsKeyboardFocus());
  }
}

TEST_F(TypingTest, ClosingTheWindowDropsIt) {
  auto* const knob = Knobs().front();
  auto& parameter = Parameter(knob->id());
  parameter.setValueNotifyingHost(0.8f);
  const float before = parameter.getValue();  // Some go in steps.
  Open(*knob).setText(parameter.getText(0.3f, 0), juce::dontSendNotification);
  Close();
  EXPECT_EQ(parameter.getValue(), before);
}

TEST_F(TypingTest, TheHintSaysSo) {
  auto& hint = Find<juce::Label>("hint");
  const auto before = hint.getText();
  juce::Component& knob = *Knobs().front();
  knob.mouseMove(OnReading(*Knobs().front()));
  EXPECT_TRUE(hint.getText().contains("click to type")) << hint.getText();
  knob.mouseMove(Mouse(knob, {4.0f, 4.0f}));
  EXPECT_EQ(hint.getText(), before);
}

class DiceTest : public EditorTest {
 protected:
  void SetUp() override {
    if (dynamic_cast<Plugin&>(*plugin).presets().chances().empty()) {
      for (const char* id : {"randomize", "randomize amount", "randomize undo"})
        EXPECT_ANY_THROW(Find(id)) << id;
      GTEST_SKIP() << "nothing to randomize";
    }
  }
  std::vector<float> Values() const {
    std::vector<float> values;
    for (auto* parameter : plugin->getParameters()) values.push_back(parameter->getValue());
    return values;
  }
  static float Furthest(const std::vector<float>& a, const std::vector<float>& b) {
    float most = 0.0f;
    for (size_t i = 0; i < a.size(); ++i) most = std::max(most, std::abs(a[i] - b[i]));
    return most;
  }
  juce::Button& Key(const juce::String& id) const { return Find<juce::Button>(id); }
  std::vector<juce::PopupMenu::Item> Amounts() const {
    auto items = Items(Find<PresetBar>("presets").Amounts());
    std::erase_if(items, [](const auto& item) { return item.isSectionHeader; });
    return items;
  }
  juce::String Ticked() const {
    juce::StringArray names;
    for (const auto& item : Amounts())
      if (item.isTicked) names.add(item.text);
    return names.joinIntoString(" ");
  }
};

TEST_F(DiceTest, MakeANewSoundEachTimeAndTheArrowBringsBackTheLast) {
  const auto start = Values();
  EXPECT_FALSE(Key("randomize undo").isEnabled());
  Key("randomize").onClick();
  const auto first = Values();
  EXPECT_GT(Furthest(start, first), 1e-6f);
  EXPECT_TRUE(Key("randomize undo").isEnabled());
  Key("randomize").onClick();
  EXPECT_GT(Furthest(first, Values()), 1e-6f);
  Key("randomize undo").onClick();
  EXPECT_LT(Furthest(first, Values()), 1e-6f);
  EXPECT_FALSE(Key("randomize undo").isEnabled());
}

TEST_F(DiceTest, GoAsFarAsTheyAreSetEvenInAnotherWindow) {
  EXPECT_EQ(Ticked(), "100%");
  for (const auto& item : Amounts())
    if (item.text == "10%") item.action();
  EXPECT_EQ(Ticked(), "10%");
  EXPECT_EQ(Key("randomize amount").getButtonText(), "10%");
  Close();
  editor.reset(plugin->createEditorAndMakeActive());
  EXPECT_EQ(Ticked(), "10%");
  const auto before = Values();
  Key("randomize").onClick();
  EXPECT_GT(Furthest(before, Values()), 0.0f);
  EXPECT_LT(Furthest(before, Values()), 0.101f);
}

TEST_F(DiceTest, AClosedWindowDropsTheAmountAboutToBeSet) {
  const auto items = Amounts();
  ASSERT_FALSE(items.empty());
  Close();
  for (const auto& item : items) item.action();
  EXPECT_EQ(dynamic_cast<Plugin&>(*plugin).presets().amount(), 1.0f);
}

// JUCE runs a menu's action a moment after the click.
TEST_F(EditorTest, ClosingTheWindowDropsWhatADropdownWasAboutToDo) {
  std::vector<std::function<void()>> actions;
  for (auto* component : Descendants())
    if (auto* dropdown = dynamic_cast<Dropdown*>(component))
      for (const auto& item : Items(dropdown->Menu())) actions.push_back(item.action);
  juce::MemoryBlock before, after;
  plugin->getStateInformation(before);
  Close();
  for (const auto& action : actions) action();
  plugin->getStateInformation(after);
  EXPECT_EQ(before, after);
}

class SheetTest : public EditorTest {
 protected:
  juce::PopupMenu More() const { return dynamic_cast<Editor&>(*editor).More(); }
  // Picks what starts with `item` from the menu.
  template <typename T = Sheet>
  T& Open(const juce::String& item) const {
    for (const auto& each : Items(More()))
      if (each.text.startsWith(item)) each.action();
    return dynamic_cast<T&>(*Showing());
  }
  Sheet* Showing() const {
    for (auto* child : editor->getChildren())
      if (auto* const sheet = dynamic_cast<Sheet*>(child)) return sheet;
    return nullptr;
  }
  const std::vector<Passage>& Passages(const juce::String& id) const {
    return Find<Reader>(id).passages();
  }
  // The letters in some text, whatever way it is laid out.
  static juce::String Letters(const juce::String& text) {
    return text.removeCharacters(" \t\r\n#*-");
  }
  static int Width(const juce::String& text, float size) {
    return static_cast<int>(std::ceil(juce::GlyphArrangement::getStringWidth(
        juce::Font(look::Type()).withPointHeight(size), text)));
  }
};

TEST_F(SheetTest, AboutSaysWhatToReport) {
  EXPECT_EQ(Showing(), nullptr);
  EXPECT_NE(Find<juce::Button>("more").onClick, nullptr);
  Close();
  for (const auto& [type, format] :
       {std::pair{juce::AudioProcessor::wrapperType_VST3, "VST3"},
        std::pair{juce::AudioProcessor::wrapperType_AudioUnit, "Audio Unit"}}) {
    juce::AudioProcessor::setTypeOfNextNewPlugin(type);
    plugin.reset(createPluginFilter());
    juce::AudioProcessor::setTypeOfNextNewPlugin(juce::AudioProcessor::wrapperType_Undefined);
    editor.reset(plugin->createEditorAndMakeActive());
    EXPECT_EQ(Open<About>("About " + plugin->getName()).Detail(),
              "Version " + ThisProduct().version + " " + format + " by muchq");
    EXPECT_TRUE(Showing()->getTitle().contains(dynamic_cast<About*>(Showing())->Detail()))
        << "A screen reader has only the title";
    Close();
  }
}

TEST_F(SheetTest, AboutHasTheChangelog) {
  Open("About");
  const auto& shown = Passages("about text");
  int versions = 0, entries = 0;
  for (const auto& line : juce::StringArray::fromLines(ThisProduct().changes)) {
    const bool version = line.startsWith("## ");
    if (!version && !line.startsWith("- ")) continue;
    ++(version ? versions : entries);
    EXPECT_TRUE(std::ranges::any_of(shown, [&](const Passage& passage) {
      return passage.kind == (version ? Passage::Kind::kHeading : Passage::Kind::kItem) &&
             passage.text.startsWith(line.fromFirstOccurrenceOf(" ", false, false));
    })) << line;
  }
  EXPECT_GT(versions, 0);
  EXPECT_GT(entries, 0);
}

TEST_F(SheetTest, AboutLeadsToTheSourceAndTheLicenses) {
  std::string opened;
  look::Backdrop backdrop(Theme());
  About about(
      ThisPlugin(*plugin), backdrop, {}, [&] { opened = "licenses"; },
      [&](const juce::URL& url) { opened = url.toString(false).toStdString(); });
  const auto click = [](juce::Component& on, const char* id) {
    dynamic_cast<juce::Button&>(*on.findChildWithID(id)).onClick();
  };
  click(about, "about licenses");
  EXPECT_EQ(opened, "licenses");
  click(about, "about source");
  EXPECT_EQ(opened, "https://github.com/muchq/MoonBase");
  // In the editor, the one takes the place of the other.
  auto& shown = Open<About>("About");
  click(shown, "about licenses");
  EXPECT_NE(dynamic_cast<Licenses*>(Showing()), nullptr);
  Showing()->Close();
  EXPECT_EQ(Showing(), &shown) << "Back is to where it was opened";
  Showing()->Close();
  EXPECT_EQ(Showing(), nullptr);
  Open("Licenses").Close();
  EXPECT_EQ(Showing(), nullptr) << "From the menu, that is the instrument";
}

TEST_F(SheetTest, ItsPosterMovesAndAnswersAClick) {
  auto& about = Open<About>("About");
  const auto at = [&](const Moment& moment) {
    about.Set(moment);
    return Picture(about);
  };
  const auto early = at({.seconds = 4.0f});
  EXPECT_FALSE(Same(early, at({.seconds = 5.0f}))) << "It stands still";
  EXPECT_TRUE(Same(early, at({.seconds = 4.0f}))) << "It isn't only the time that it shows";
  EXPECT_FALSE(Same(early, at({.seconds = 4.0f, .poked = 0.3f, .pokes = 1}))) << "Not when clicked";
  EXPECT_FALSE(Same(early, at({.seconds = 4.0f, .lean = {0.8f, 0.5f}}))) << "Nor for the mouse";
  about.Set({.seconds = 4.0f});
  about.mouseDown(Mouse(about, about.layout().window.getCentre().toFloat()));
  EXPECT_EQ(Showing(), &about) << "A click on the poster isn't outside it";
  EXPECT_EQ(about.moment().pokes, 1);
  EXPECT_EQ(about.moment().poked, 0.0f);
}

TEST_F(SheetTest, ASlowPosterHoldsUpNothing) {
  std::promise<void> release;
  std::atomic<bool> drawn = false;
  const Poster slow{{}, [&, go = release.get_future().share()](auto&, auto, const auto&) {
                      go.wait_for(std::chrono::seconds(10));
                      drawn = true;
                    }};
  look::Backdrop backdrop(Theme());
  About about(ThisPlugin(*plugin), backdrop, slow, [] {}, [](const auto&) {});
  about.setLookAndFeel(&editor->getLookAndFeel());
  about.setSize(400, 300);
  about.seen = [] { return true; };
  about.timerCallback();
  about.timerCallback();
  Picture(about);
  EXPECT_FALSE(drawn);
  release.set_value();
  const auto deadline = juce::Time::getMillisecondCounter() + 60'000;
  while (!drawn && juce::Time::getMillisecondCounter() < deadline) juce::Thread::sleep(1);
  ASSERT_TRUE(drawn) << "It never started";
}

// One in a window of its own, with whatever poster.
class PosterTest : public SheetTest {
 protected:
  PosterTest() {
    host.setLookAndFeel(&editor->getLookAndFeel());
    host.setSize(400, 300);  // Small, as a sanitizer takes long over each pixel.
  }
  ~PosterTest() override { host.setLookAndFeel(nullptr); }

  // There are no windows without a screen, so it can `pretend` to be in one.
  About& Show(std::function<void()> draw, bool pretend = true) {
    about = std::make_unique<About>(
        ThisPlugin(*plugin), backdrop,
        Poster{{},
               [this, draw = std::move(draw)](auto&, auto, const auto&) {
                 ++drawn;
                 draw();
               }},
        [] {}, [](const auto&) {});
    if (pretend) about->seen = [] { return true; };
    about->Show(host);
    return *about;
  }
  void RunTimers(int ms, const std::function<bool()>& until = [] { return false; }) {
    const auto end = juce::Time::getMillisecondCounter() + static_cast<juce::uint32>(ms);
    while (!until() && juce::Time::getMillisecondCounter() < end) {
      juce::Thread::sleep(2);
      juce::Timer::callPendingTimersSynchronously();
    }
  }

  juce::Component host;
  look::Backdrop backdrop{Theme()};
  std::atomic<int> drawn = 0;
  std::unique_ptr<About> about;
};

TEST_F(PosterTest, MovesByItselfWhileItIsOpen) {
  auto& about = Show([] {});
  const auto repaints = std::make_shared<RepaintRecorder::Areas>();
  about.setCachedComponentImage(new RepaintRecorder(about.getLocalBounds(), repaints));
  repaints->clear();
  RunTimers(60'000, [&] { return drawn > 2; });
  EXPECT_GT(drawn, 2);
  EXPECT_EQ(repaints->getBounds(), about.layout().window);
  about.setCachedComponentImage(nullptr);
  about.mouseDown(Mouse(about, about.layout().window.getCentre().toFloat()));

  about.Close();
  const int before = drawn;
  RunTimers(100);
  EXPECT_EQ(drawn, before) << "It goes on when closed";
  about.Show(host);
  EXPECT_EQ(about.moment().seconds, 0.0f) << "It arrives again";
  EXPECT_EQ(about.moment().pokes, 0);
}

TEST_F(PosterTest, TakesOnlySoMuchOfTheComputer) {
  for (const int slow_ms : {0, 20}) {
    auto& about = Show([=] { juce::Thread::sleep(slow_ms); });
    drawn = 0;
    const double start = juce::Time::getMillisecondCounterHiRes();
    double passed = 0.0;
    while ((passed = juce::Time::getMillisecondCounterHiRes() - start) < 400.0) {
      about.timerCallback();
      juce::Thread::sleep(1);
    }
    EXPECT_LE(drawn, passed / std::max(30, 2 * slow_ms) + 2.0) << slow_ms;
  }
}

TEST_F(PosterTest, RestsWithoutAWindow) {
  Show([] {}, false);
  RunTimers(200);
  EXPECT_EQ(drawn, 0);
}

TEST_F(PosterTest, RestsWhileItsWindowIsHidden) {
  if (juce::Desktop::getInstance().getDisplays().getPrimaryDisplay() == nullptr)
    GTEST_SKIP() << "There are no windows without a screen: run this under xvfb-run";
  host.addToDesktop(0);
  host.setVisible(true);
  Show([] {}, false);
  RunTimers(60'000, [&] { return drawn > 0; });
  EXPECT_GT(drawn, 0);
  const auto rests = [&] {
    RunTimers(100);
    const int before = drawn;
    RunTimers(200);
    return drawn == before;
  };
  const auto moves = [&] {
    const int before = drawn;
    RunTimers(60'000, [&] { return drawn > before + 1; });
    return drawn > before + 1;
  };
  host.setVisible(false);
  EXPECT_TRUE(rests());
  host.setVisible(true);
  EXPECT_TRUE(moves());
  host.removeFromDesktop();  // As a host does that keeps an editor for later.
  EXPECT_TRUE(rests()) << "With no window at all";
  host.addToDesktop(0);
  EXPECT_TRUE(moves());
}

TEST_F(PosterTest, LayingItOutAgainWaitsForTheFrame) {
  auto& about = Show([] {});
  for (int i = 0; i < 10; ++i) {
    about.timerCallback();
    about.Show(host);  // A thread sanitizer sees it if this doesn't.
  }
}

TEST_F(PosterTest, OneThatFailsIsOnlyAPosterMissing) {
  auto& about = Show([] { throw std::bad_alloc(); });
  EXPECT_NO_THROW(RunTimers(60'000, [&] { return drawn > 0; }));
  EXPECT_NO_THROW(RunTimers(100));
  EXPECT_NO_THROW(about.Close());
}

TEST_F(SheetTest, EveryEditorSharesThePicturesOfItsPages) {
  look::Backdrop backdrop(Theme());
  const juce::Rectangle<int> all(400, 300);
  const look::Backdrop::Layout one{all, all.reduced(40), {}, {}},
      other{all, all.reduced(60), {}, {}};
  const auto first = backdrop.PageFor(one).panel;
  EXPECT_NE(backdrop.PageFor(other).panel, first);
  EXPECT_EQ(backdrop.PageFor(one).panel, first);
}

TEST_F(SheetTest, NothingUnderAPageIsDrawn) {
  const auto shown = [&] {
    return std::ranges::count_if(editor->getChildren(), [](auto* c) { return c->isVisible(); });
  };
  const auto before = shown();
  Open("Licenses");
  EXPECT_EQ(shown(), before) << "The page, but not the window";
  Showing()->Close();
  EXPECT_EQ(shown(), before);
}

TEST_F(SheetTest, FramesComeWithoutHoldingUpTheHost) {
  auto& about = Open<About>("About");
  about.seen = [] { return true; };
  const auto empty = Picture(about);
  about.timerCallback();
  EXPECT_TRUE(Same(empty, Picture(about))) << "It waited for the first";
  const auto deadline = juce::Time::getMillisecondCounter() + 60'000;
  while (Same(empty, Picture(about)) && juce::Time::getMillisecondCounter() < deadline) {
    juce::Thread::sleep(5);
    about.timerCallback();
  }
  EXPECT_FALSE(Same(empty, Picture(about))) << "None came";
  EXPECT_GT(about.moment().seconds, 0.0f);
  // Under a sanitizer, one still being drawn shows.
  about.timerCallback();
  about.Close();
  Open("About");
  about.timerCallback();
  Close();
}

TEST_F(SheetTest, AboutReadsWhateverThePosterDoes) {
  auto& about = Open<About>("About");
  const auto name = plugin->getName();
  const auto quiet = Brand::Quiet(Theme());
  const auto changes = Find("about text").getBounds();
  EXPECT_LE(Width(name, about.name_size()), about.name_area().getWidth());
  EXPECT_GE(about.name_size(), 3.0f * look::kTextSize);
  EXPECT_LE(Width(about.Detail() + " Audio Unit", look::kTextSize), about.detail_area().getWidth());
  about.Set({.seconds = 4.0f});
  const auto written = Picture(about, 2.0f);
  EXPECT_GT(Pixels(written.getClippedImage(about.name_area() * 2), Theme().ink), 1000);
  EXPECT_GT(Pixels(written.getClippedImage(changes * 2), quiet), 300);
  EXPECT_GT(Pixels(written.getClippedImage(about.detail_area() * 2), quiet), 100);
  if (!about.line_area().isEmpty()) {
    EXPECT_GT(Pixels(written.getClippedImage(about.line_area() * 2), Theme().ink), 100);
  }
  for (auto* child : about.getChildren()) child->setVisible(false);
  about.words = false;
  for (const auto& moment :
       {Moment{}, Moment{.seconds = 1.0f}, Moment{.seconds = 6.3f}, Moment{.seconds = 21.0f},
        Moment{.seconds = 9.0f, .poked = 0.1f, .pokes = 1, .lean = {1.0f, 1.0f}},
        Moment{.seconds = 13.0f, .poked = 0.5f, .pokes = 2, .lean = {-1.0f, -1.0f}}}) {
    about.Set(moment);
    const auto bare = Picture(about);
    EXPECT_GE(LeastContrast(bare, about.name_area(), Theme().ink), 4.5f) << moment.seconds;
    EXPECT_GE(LeastContrast(bare, about.line_area(), Theme().ink), 4.5f) << moment.seconds;
    EXPECT_GE(LeastContrast(bare, about.detail_area(), quiet), 4.5f) << moment.seconds;
    EXPECT_GE(LeastContrast(bare, changes, quiet), 4.5f) << moment.seconds;
  }
}

TEST_F(SheetTest, LicensesHaveTheTermsOfEverythingInIt) {
  Open("Licenses");
  const auto notices = Notices();
  EXPECT_GT(notices.size(), 10u);
  const auto shown = [&] {
    juce::String all;
    for (const auto& passage : Passages("license terms")) all << passage.text;
    return Letters(all);
  };
  EXPECT_TRUE(shown().contains(Letters(notices.front().text))) << "The first isn't open";
  for (const auto& notice : notices) {
    Find<juce::Button>("license " + notice.name).setToggleState(true, juce::sendNotificationSync);
    EXPECT_EQ(Passages("license terms").front().text, (notice.name + " " + notice.version).trim());
    EXPECT_FALSE(notice.text.trim().isEmpty()) << notice.name;
    EXPECT_TRUE(shown().contains(Letters(notice.license))) << notice.name;
    EXPECT_TRUE(shown().contains(Letters(notice.text))) << notice.name;
  }
}

TEST_F(SheetTest, LicensesRead) {
  auto& licenses = Open<Licenses>("Licenses");
  const auto terms = Find("license terms").getBounds(), list = Find("license list").getBounds();
  const auto written = Picture(licenses, 2.0f);
  for (const auto& area : {terms, list})
    EXPECT_GT(Pixels(written.getClippedImage(area * 2), Theme().muted), 300) << area.toString();
  for (auto* child : licenses.getChildren()) child->setVisible(false);
  const auto bare = Picture(licenses);
  EXPECT_GE(LeastContrast(bare, terms, Theme().muted), 4.5f);
  EXPECT_GE(LeastContrast(bare, list, Theme().muted), 4.5f);
}

TEST_F(SheetTest, EachClosesInThreeWaysAndOpensAgain) {
  for (const char* item : {"About", "Licenses"}) {
    EXPECT_TRUE(Open(item).keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)));
    EXPECT_EQ(Showing(), nullptr);
    Open(item);
    Find<juce::Button>("sheet close").onClick();
    EXPECT_EQ(Showing(), nullptr);
    auto& sheet = Open(item);
    for (const auto& card : sheet.layout().cards)
      sheet.mouseDown(Mouse(sheet, card.getCentre().toFloat()));
    EXPECT_EQ(Showing(), &sheet) << "A click on a card isn't outside them";
    sheet.mouseDown(Mouse(sheet, {2.0f, 2.0f}));
    EXPECT_EQ(Showing(), nullptr);
  }
}

// Which may be playing notes, so only the sheet itself takes any, for Escape.
TEST_F(SheetTest, EachLeavesOtherKeysToTheHost) {
  for (const char* item : {"About", "Licenses"}) {
    auto& sheet = Open(item);
    EXPECT_FALSE(sheet.keyPressed(juce::KeyPress(juce::KeyPress::spaceKey)));
    EXPECT_EQ(Showing(), &sheet);
    EXPECT_TRUE(sheet.getWantsKeyboardFocus());
    for (const auto* each : Descendants())
      if (sheet.isParentOf(each))
        EXPECT_FALSE(each->getWantsKeyboardFocus()) << each->getComponentID();
    sheet.Close();
  }
}

TEST_F(SheetTest, EachCoversTheEditorOnTheGrid) {
  for (const char* item : {"About", "Licenses"}) {
    auto& sheet = Open(item);
    EXPECT_EQ(sheet.getBounds(), editor->getLocalBounds());
    EXPECT_EQ(editor->getChildren().getLast(), &sheet) << "Something is over it";
    EXPECT_TRUE(sheet.isOpaque()) << "What is under it would be drawn for nothing";
    auto all = sheet.layout().cards;
    all.push_back(sheet.layout().window);
    for (auto* child : sheet.getChildren()) {
      const auto area = child->getBounds();
      if (child->getComponentID() != "sheet close")
        EXPECT_TRUE(std::ranges::any_of(all, [&](const auto& each) { return each.contains(area); }))
            << child->getComponentID();
      for (auto* other : sheet.getChildren())
        EXPECT_TRUE(other == child || !other->getBounds().intersects(area))
            << child->getComponentID() << " overlaps " << other->getComponentID();
    }
    for (auto* child : sheet.getChildren()) all.push_back(child->getBounds());
    for (const auto& area : all) {
      EXPECT_FALSE(area.isEmpty());
      EXPECT_TRUE(sheet.getLocalBounds().contains(area)) << area.toString();
      for (const int edge : {area.getX(), area.getY(), area.getRight(), area.getBottom()})
        EXPECT_EQ(edge % look::kGrid, 0) << item << " " << area.toString();
    }
    sheet.Close();
  }
}

TEST_F(SheetTest, ItsMenuOpensInsideTheWindow) {
  if (juce::Desktop::getInstance().getDisplays().getPrimaryDisplay() == nullptr)
    GTEST_SKIP() << "JUCE needs a screen to place a menu: run this under xvfb-run";
  const auto count = editor->getNumChildComponents();
  Find<juce::Button>("more").onClick();
  ASSERT_EQ(editor->getNumChildComponents(), count + 1);
  const auto menu = editor->getChildComponent(count)->getBounds();
  EXPECT_TRUE(editor->getLocalBounds().contains(menu)) << menu.toString();
  juce::PopupMenu::dismissAllActiveMenus();
}

TEST_F(SheetTest, AClosedWindowOpensNothing) {
  const auto items = Items(More());
  EXPECT_EQ(items.size(), 2u);
  Close();
  for (const auto& item : items) item.action();  // Under a sanitizer, a stale window shows.
}

TEST_F(SheetTest, SaveTheirPictures) {
  const char* const dir = std::getenv("TEST_UNDECLARED_OUTPUTS_DIR");
  if (dir == nullptr) GTEST_SKIP() << "nowhere to put them";
  const auto save = [&](const char* name) {
    juce::FileOutputStream out(juce::File(dir).getChildFile(juce::String(name) + ".png"));
    EXPECT_TRUE(juce::PNGImageFormat().writeImageToStream(Picture(*editor, 2.0f), out));
  };
  auto& about = Open<About>("About");
  about.Set({.seconds = 4.0f});
  save("About");
  about.Set({.seconds = 9.0f, .poked = 0.35f, .pokes = 1});
  save("Clicked");
  about.Close();
  Open("Licenses");
  save("Licenses");
}

TEST_F(EditorTest, EverythingSitsOnTheGrid) {
  const auto on_grid = [](int length) { return length % look::kGrid == 0; };
  // A mark at the bottom of a dial, where its ring is open, half a cell down to clear the cap.
  const auto in_the_gap = [](const juce::Component& mark, const juce::Component& dial) {
    return dynamic_cast<const DepthDial*>(&mark) != nullptr &&
           dynamic_cast<const look::Dial*>(&dial) != nullptr &&
           mark.getBounds().getCentreX() == dial.getBounds().getCentreX() &&
           mark.getBottom() == dial.getBottom() + look::kGrid / 2 && mark.getHeight() == kDepth;
  };
  const auto in_sight = [&](const juce::Component* component) {
    for (; component != editor.get(); component = component->getParentComponent())
      if (!component->isVisible()) return false;
    return true;
  };
  for (const bool open : {false, true}) {
    auto* const fold = dynamic_cast<Fold*>(editor->findChildWithID("fx"));
    if (fold != nullptr) fold->setToggleState(open, juce::sendNotificationSync);
    EXPECT_TRUE(on_grid(editor->getWidth()) && on_grid(editor->getHeight()));
    ASSERT_FALSE(Descendants().empty());
    for (auto* component : Descendants()) {
      // A shut row is below the window.
      if (fold != nullptr && !open && !in_sight(component)) continue;
      const auto bounds =
          editor->getLocalArea(component->getParentComponent(), component->getBounds());
      const bool lowered = std::ranges::any_of(
          component->getParentComponent()->getChildren(),
          [&](const auto* sibling) { return in_the_gap(*component, *sibling); });
      const int top = bounds.getY() - (lowered ? look::kGrid / 2 : 0);
      EXPECT_TRUE(on_grid(bounds.getX()) && on_grid(top) && on_grid(bounds.getWidth()) &&
                  on_grid(bounds.getHeight()))
          << component->getComponentID() << " " << bounds.toString();
      EXPECT_FALSE(bounds.isEmpty()) << component->getComponentID();
      EXPECT_TRUE(editor->getLocalBounds().contains(bounds)) << component->getComponentID();
      for (auto* sibling : component->getParentComponent()->getChildren())
        EXPECT_TRUE(sibling == component || !sibling->isVisible() || !component->isVisible() ||
                    in_the_gap(*sibling, *component) || in_the_gap(*component, *sibling) ||
                    !sibling->getBounds().intersects(component->getBounds()))
            << component->getComponentID() << " overlaps " << sibling->getComponentID();
    }
  }
}

// The row of effects, in an editor that has one.
class FoldTest : public SheetTest {
 protected:
  void SetUp() override {
    if (editor->findChildWithID("fx") == nullptr) GTEST_SKIP() << "no effects";
  }
  Fold& Bar() const { return Find<Fold>("fx"); }
  void Click() const { Bar().setToggleState(!Bar().getToggleState(), juce::sendNotificationSync); }
  // The card a control is on.
  juce::Component& Card(const char* id) const { return *Find(id).getParentComponent(); }
  void Reopen() {
    Close();
    editor.reset(plugin->createEditorAndMakeActive());
  }
};

TEST_F(FoldTest, ItIsShutUntilItIsClickedAndTheWindowGrowsToHoldIt) {
  const auto shut = editor->getBounds();
  const auto hint = shut.getHeight() - Find("hint").getY();
  for (const char* id : {"delay_on", "reverb_on"}) EXPECT_FALSE(Card(id).isVisible());
  Click();
  EXPECT_EQ(editor->getWidth(), shut.getWidth());
  EXPECT_EQ(editor->getHeight() - Find("hint").getY(), hint);
  for (const char* id : {"delay_on", "reverb_on"}) {
    EXPECT_TRUE(Card(id).isVisible());
    EXPECT_GE(Card(id).getY(), Bar().getBottom());
    EXPECT_LE(Card(id).getBottom(), Find("hint").getY());
  }
  Click();
  EXPECT_EQ(editor->getBounds(), shut);
  EXPECT_LE(Bar().getBottom(), Find("hint").getY());
}

TEST_F(FoldTest, ItIsTheSameInTheNextWindowAndTheNextProject) {
  Click();
  const int open = editor->getHeight();
  Reopen();
  EXPECT_EQ(editor->getHeight(), open);
  EXPECT_TRUE(Card("reverb_on").isVisible());
  juce::MemoryBlock project;
  plugin->getStateInformation(project);
  Close();
  plugin.reset(createPluginFilter());
  plugin->setStateInformation(project.getData(), static_cast<int>(project.getSize()));
  editor.reset(plugin->createEditorAndMakeActive());
  EXPECT_EQ(editor->getHeight(), open);
}

TEST_F(FoldTest, ItFollowsAProjectOpenedUnderTheWindow) {
  juce::MemoryBlock shut;
  plugin->getStateInformation(shut);
  const int height = editor->getHeight();
  Click();
  plugin->setStateInformation(shut.getData(), static_cast<int>(shut.getSize()));
  EXPECT_TRUE(Bar().isTimerRunning());
  Bar().timerCallback();
  EXPECT_EQ(editor->getHeight(), height);
  EXPECT_FALSE(Bar().getToggleState());
  EXPECT_FALSE(Card("reverb_on").isVisible());
}

TEST_F(FoldTest, APageCoversTheWindowAsAProjectFoldsIt) {
  juce::MemoryBlock shut, open;
  plugin->getStateInformation(shut);
  Click();
  plugin->getStateInformation(open);
  auto& about = Open<About>("About");
  for (const auto* project : {&shut, &open}) {
    const int before = editor->getHeight();
    plugin->setStateInformation(project->getData(), static_cast<int>(project->getSize()));
    Bar().timerCallback();
    EXPECT_NE(editor->getHeight(), before);
    EXPECT_EQ(about.getBounds(), editor->getLocalBounds());
  }
}

TEST_F(FoldTest, WhatIsAboveStaysWhereItIs) {
  const int half = Find<Fold>("fx").getY() / 2;
  const auto above = [&] {
    return Picture(*editor).getClippedImage(
        {look::kGrid, look::kGrid, editor->getWidth() / 2, half});
  };
  const auto shut = above();
  Click();
  const auto open = above();
  int moved = 0;
  for (int y = 0; y < half; ++y)
    for (int x = 0; x < shut.getWidth(); ++x)
      moved += shut.getPixelAt(x, y) != open.getPixelAt(x, y);
  EXPECT_EQ(moved, 0);
}

TEST_F(FoldTest, AScreenReaderHearsWhetherItIsOpen) {
  const auto state = [&] { return Bar().createAccessibilityHandler()->getCurrentState(); };
  EXPECT_TRUE(state().isCollapsed());
  Click();
  EXPECT_TRUE(state().isExpanded());
  EXPECT_FALSE(state().isCheckable()) << "Or it is heard as on, beside effects that are off";
}

TEST_F(FoldTest, ItSaysWhatIsOnEvenShut) {
  const auto blue = [&] { return Pixels(Picture(Bar(), 2.0f), Theme().blue); };
  EXPECT_EQ(Bar().getTitle(), "FX: Delay off, Reverb off");
  EXPECT_EQ(blue(), 0);
  Parameter("reverb_on").setValueNotifyingHost(1.0f);
  EXPECT_EQ(Bar().getTitle(), "FX: Delay off, Reverb on");
  const int one = blue();
  EXPECT_GT(one, 20);
  Parameter("delay_on").setValueNotifyingHost(1.0f);
  EXPECT_EQ(Bar().getTitle(), "FX: Delay on, Reverb on");
  EXPECT_GT(blue(), one);
}

TEST_F(FoldTest, KnobsSayWhenNothingUsesThem) {
  const auto used = [&](const char* id) {
    return dynamic_cast<Knob&>(*Find(id).getParentComponent()).in_use();
  };
  const auto delay = [&](bool on) {
    for (const char* id : {"delay_feedback", "delay_mix"}) EXPECT_EQ(used(id), on) << id;
  };
  const auto reverb = [&](bool on) {
    for (const char* id : {"reverb_size", "reverb_decay", "reverb_damping", "reverb_mix"})
      EXPECT_EQ(used(id), on) << id;
  };
  delay(false), reverb(false);
  EXPECT_FALSE(used("delay_time"));
  Parameter("reverb_on").setValueNotifyingHost(1.0f);
  delay(false), reverb(true);
  Parameter("delay_on").setValueNotifyingHost(1.0f);
  delay(true), reverb(true);
  EXPECT_FALSE(used("delay_time")) << "Synced";
  Parameter("delay_sync").setValueNotifyingHost(0.0f);
  EXPECT_TRUE(used("delay_time"));
}

TEST_F(FoldTest, SavesItsPictures) {
  const char* const dir = std::getenv("TEST_UNDECLARED_OUTPUTS_DIR");
  if (dir == nullptr) GTEST_SKIP() << "nowhere to put them";
  const auto save = [&](const char* name) {
    juce::FileOutputStream out(juce::File(dir).getChildFile(name));
    EXPECT_TRUE(juce::PNGImageFormat().writeImageToStream(Picture(*editor, 2.0f), out));
  };
  Parameter("reverb_on").setValueNotifyingHost(1.0f);
  save("fx-shut.png");
  Click();
  save("fx-open.png");
}

TEST_F(EditorTest, EveryRowEndsAtTheRightEdge) {
  std::map<int, int> ends;  // By each row's top.
  for (auto* child : editor->getChildren())
    if (dynamic_cast<Section*>(child) != nullptr)
      ends[child->getY()] = std::max(ends[child->getY()], child->getRight());
  EXPECT_FALSE(ends.empty());
  for (const auto& [top, right] : ends)
    EXPECT_EQ(right, editor->getWidth() - 2 * look::kGrid) << top;
}

TEST_F(EditorTest, ACardSpreadsItsSpareRoomEvenly) {
  for (auto* child : editor->getChildren()) {
    if (dynamic_cast<Section*>(child) == nullptr) continue;
    std::vector<int> edges;  // Of its controls, from the left.
    for (auto* control : child->getChildren())
      if (dynamic_cast<Control*>(control) != nullptr)
        edges.insert(edges.end(), {control->getX(), control->getRight()});
    if (edges.empty()) continue;  // Handles alone.
    edges.push_back(child->getWidth() - edges.front());
    std::vector<int> gaps;  // After each control, in cells.
    for (size_t i = 1; i < edges.size(); i += 2)
      gaps.push_back((edges[i + 1] - edges[i]) / look::kGrid);
    const auto [least, most] = std::ranges::minmax(gaps);
    EXPECT_GE(least, 0) << child->getBounds().toString();
    EXPECT_LE(most - least, 1) << child->getBounds().toString();
  }
}

// Whatever can move a knob can be dragged there, and its mark is easy to hit.
TEST_F(EditorTest, EverySourceHasAHandleAndAMarkOfItsOwn) {
  std::set<juce::String> handles;
  std::set<SourceView::Mark> shapes;
  for (auto* component : Descendants())
    if (const auto* handle = dynamic_cast<SourceHandle*>(component)) {
      handles.insert(handle->source().name);
      EXPECT_TRUE(shapes.insert(handle->source().mark).second) << handle->source().name;
    }
  for (auto* component : Descendants()) {
    auto* const knob = dynamic_cast<Knob*>(component);
    if (knob == nullptr || !knob->routable()) continue;
    std::set<juce::String> marks;
    juce::RectangleList<int> taken;
    for (auto* child : knob->getChildren()) {
      const auto* const mark = dynamic_cast<DepthDial*>(child);
      if (mark == nullptr) continue;
      marks.insert(mark->source().name);
      const auto area = mark->getBounds();
      EXPECT_GE(area.getWidth() * area.getHeight(), 16 * 24) << mark->getComponentID();
      EXPECT_FALSE(taken.intersectsRectangle(area)) << mark->getComponentID();
      EXPECT_EQ(knob->getComponentAt(area.getCentre()), mark) << mark->getComponentID();
      taken.add(area);
    }
    EXPECT_EQ(marks, handles) << knob->id();
  }
}

// A mark in the gap of its ring leaves the whole cap to turn the knob with.
TEST_F(EditorTest, ACapTurnsItsKnobWhereverItIsTaken) {
  for (auto* component : Descendants()) {
    auto* const dial = dynamic_cast<look::Dial*>(component);
    if (dial == nullptr) continue;
    const int radius = dial->getWidth() / 2 - static_cast<int>(4.0f * look::kStroke);
    auto& knob = *dial->getParentComponent();
    for (int x = -radius; x < radius; ++x)
      for (int y = -radius; y < radius; ++y) {
        if (x * x + y * y >= radius * radius) continue;
        const auto at = dial->getBounds().getCentre() + juce::Point(x, y);
        ASSERT_EQ(knob.getComponentAt(at), dial) << dial->getTitle() << " " << at.toString();
      }
  }
}

// A knob can have the same name as what moves it.
TEST_F(EditorTest, AHandleIsNotTakenForAKnob) {
  std::set<juce::String> names;
  for (auto* component : Descendants())
    if (dynamic_cast<look::Dial*>(component) != nullptr) names.insert(component->getTitle());
  for (auto* component : Descendants())
    if (dynamic_cast<SourceHandle*>(component) != nullptr)
      EXPECT_FALSE(names.contains(component->getTitle())) << component->getTitle();
}

// Over the dial, which is darker or lighter than the card.
TEST_F(EditorTest, AMarkInADialIsReadable) {
  std::vector<std::pair<juce::Rectangle<int>, juce::Colour>> marks;
  for (auto* component : Descendants()) {
    auto* const mark = dynamic_cast<DepthDial*>(component);
    if (mark == nullptr) continue;
    auto& knob = *mark->getParentComponent();
    for (auto* child : knob.getChildren())
      if (dynamic_cast<look::Dial*>(child) != nullptr &&
          child->getBounds().intersects(mark->getBounds()))
        marks.emplace_back(editor->getLocalArea(mark, mark->getLocalBounds())
                               .removeFromBottom(kDepth)
                               .withSizeKeepingCentre(look::kGrid, look::kGrid),
                           mark->source().colour);
    mark->setVisible(false);
  }
  const auto dials = Picture(*editor);
  for (const auto& [area, colour] : marks) {
    EXPECT_GE(LeastContrast(dials, area, colour), 3.0f) << area.toString();
    EXPECT_GE(LeastContrast(dials, area, Theme().muted), 3.0f) << area.toString();
  }
}

TEST_F(EditorTest, SourcesHaveRoomForTheirNames) {
  for (auto* component : Descendants()) {
    const auto* handle = dynamic_cast<SourceHandle*>(component);
    if (handle == nullptr) continue;
    const float text =
        juce::GlyphArrangement::getStringWidth(juce::Font(look::Type()), handle->source().name);
    // The mark before it, and as much room after it as before the mark.
    EXPECT_GE(static_cast<float>(handle->getWidth()), 2.5f * look::kGrid + text + look::kGrid)
        << handle->source().name;
  }
}

TEST_F(EditorTest, SaysWhichPluginItIsAndWhoMadeIt) {
  auto& brand = Find<Brand>("brand");
  EXPECT_EQ(brand.getTitle(), plugin->getName() + " by muchq");
  EXPECT_EQ(brand.createAccessibilityHandler()->getRole(), juce::AccessibilityRole::staticText);
  const auto picture = Picture(brand, 2.0f);
  const auto drawn = [&](juce::Rectangle<int> area, juce::Colour colour) {
    return Pixels(picture.getClippedImage(area * 2), colour);
  };
  EXPECT_GT(drawn(brand.Mark(), Theme().ink), 100);
  for (const auto& [text, area, colour] :
       {std::tuple{plugin->getName(), brand.Name(), Theme().ink},
        std::tuple{juce::String(Brand::kMaker), brand.Maker(), Brand::Quiet(Theme())}}) {
    EXPECT_GT(drawn(area, colour), 100) << text;
    EXPECT_GE(static_cast<float>(area.getWidth()),
              juce::GlyphArrangement::getStringWidth(juce::Font(look::Type()), text))
        << text;
  }
}

TEST_F(EditorTest, ItsNameIsAtTheLeftOfThePresetsAndNoButton) {
  auto& brand = Find<Brand>("brand");
  const auto& presets = Find("presets");
  EXPECT_EQ(brand.getX(), 2 * look::kGrid);
  EXPECT_EQ(brand.getY(), presets.getY());
  EXPECT_EQ(brand.getHeight(), presets.getHeight());
  // In the middle, unless the name is in the way.
  const int off = presets.getBounds().getCentreX() - editor->getWidth() / 2;
  const int gap = presets.getX() - brand.getRight();
  EXPECT_GE(gap, look::kGrid);
  if (gap > look::kGrid) EXPECT_LE(std::abs(off), look::kGrid);
  const auto& more = Find("more");
  EXPECT_EQ(more.getX(), presets.getRight());
  EXPECT_EQ(more.getY(), presets.getY());
  EXPECT_EQ(more.getHeight(), presets.getHeight());
  EXPECT_FALSE(brand.hitTest(brand.getWidth() / 2, brand.getHeight() / 2));
}

TEST_F(EditorTest, ASoundOfYoursIsSavedOrItSaysWhyNot) {
  const juce::String before(std::getenv("HOME"));
  const auto home = juce::File(::testing::TempDir()).getNonexistentChildFile("home", "", false);
  const auto open = [&] {
    Close();
    plugin.reset(createPluginFilter());
    editor.reset(plugin->createEditorAndMakeActive());
  };
  const auto save_as = [&](const juce::String& name) {
    Find<juce::Button>("preset save").onClick();
    auto& typed = Find<juce::TextEditor>("preset typed");
    typed.setText(name);
    typed.onReturnKey();
  };
  setenv("HOME", home.getFullPathName().toRawUTF8(), 1);
  open();
  save_as("Mine");
  const auto files = home.findChildFiles(juce::File::findFiles, true, "Mine.*");
  ASSERT_EQ(files.size(), 1);
  EXPECT_EQ(Find<juce::Button>("preset name").getButtonText(), "Mine");

  const auto folder = files[0].getParentDirectory();
  ASSERT_TRUE(folder.deleteRecursively());
  ASSERT_TRUE(folder.create());  // A file is in the way.
  open();
  save_as(juce::String::repeatedString("Long ", 13));
  const auto& note = Find<juce::Label>("preset note");
  EXPECT_TRUE(note.isVisible());
  EXPECT_TRUE(note.getText().endsWith("~/" + folder.getRelativePathFrom(home))) << note.getText();
  EXPECT_TRUE(editor->getLocalBounds().contains(note.getBounds())) << note.getBounds().toString();

  Close();
  setenv("HOME", before.toRawUTF8(), 1);
  home.deleteRecursively();
}

class TextTest : public EditorTest {
 protected:
  void ExpectReadable();
};

void TextTest::ExpectReadable() {
  // Where names, readings and titles go, by what is drawn there.
  std::vector<juce::Rectangle<int>> names, readings, titles, marks;
  std::vector<SourceView> sources;
  const auto line = [](juce::Rectangle<int> row) {  // The letters, in the middle of it.
    return row.withSizeKeepingCentre(row.getWidth(), 2 * look::kGrid);
  };
  for (auto* component : Descendants()) {
    const auto* const card = component->findParentComponentOfClass<Section>();
    if (!component->isVisible() || (card != nullptr && !card->isVisible())) continue;
    auto area = editor->getLocalArea(component, component->getLocalBounds());
    if (dynamic_cast<Control*>(component) != nullptr) {
      names.push_back(line(area.removeFromTop(kTextRow)));
      readings.push_back(line(area.removeFromBottom(kTextRow)));
    }
    if (dynamic_cast<DepthDial*>(component) != nullptr)
      marks.push_back(
          area.removeFromBottom(kDepth).withSizeKeepingCentre(look::kGrid, look::kGrid));
    if (const auto* section = dynamic_cast<Section*>(component);
        section != nullptr && section->handle() == nullptr)
      titles.push_back(line(area.reduced(2 * kPad, kPad).removeFromTop(kTextRow)));
    if (const auto* handle = dynamic_cast<SourceHandle*>(component))
      sources.push_back(handle->source());
  }
  ASSERT_FALSE(names.empty() || readings.empty() || titles.empty());
  if (auto* const fold = dynamic_cast<Fold*>(editor->findChildWithID("fx"))) {
    // It has a plate of its own, whose edges have no words.
    const auto drawn = fold->createComponentSnapshot(fold->getLocalBounds());
    juce::RectangleList<int> words;
    for (int y = 0; y < drawn.getHeight(); ++y)
      for (int x = 0; x < drawn.getWidth(); ++x)
        if (drawn.getPixelAt(x, y).getAlpha() > 0) words.addWithoutMerging({x, y, 1, 1});
    ASSERT_FALSE(words.isEmpty());
    titles.push_back(words.getBounds() + fold->getPosition());
  }
  const auto hint = Find("hint").getBounds();
  const auto& brand = Find<Brand>("brand");
  const auto name = brand.Name() + brand.getPosition();
  const auto maker = brand.Maker() + brand.getPosition();
  const auto mark = brand.Mark() + brand.getPosition();
  for (auto* child : editor->getChildren()) child->setVisible(false);
  const auto panel = Picture(*editor);
  EXPECT_GE(LeastContrast(panel, hint, Theme().ink), 4.5f);
  EXPECT_GE(LeastContrast(panel, name, Theme().ink), 4.5f);
  EXPECT_GE(LeastContrast(panel, maker, Brand::Quiet(Theme())), 4.5f);
  EXPECT_GE(LeastContrast(panel, mark, Theme().ink), 3.0f);
  for (const auto& area : names)
    EXPECT_GE(LeastContrast(panel, area, Theme().ink), 7.0f) << area.toString();
  for (const auto& area : readings)
    for (const auto& source : sources)
      EXPECT_GE(LeastContrast(panel, area, source.text), 4.5f) << source.name << area.toString();
  readings.insert(readings.end(), titles.begin(), titles.end());
  for (const auto& area : readings)
    EXPECT_GE(LeastContrast(panel, area, Theme().muted), 4.5f) << area.toString();
  for (const auto& area : marks) {
    EXPECT_GE(LeastContrast(panel, area, Theme().muted), 3.0f) << area.toString();
    for (const auto& source : sources)
      EXPECT_GE(LeastContrast(panel, area, source.colour), 3.0f) << source.name << area.toString();
  }
  for (const auto& source : sources)
    EXPECT_GE(Contrast(Theme().name, source.colour), 4.5f) << source.name;
}

TEST_F(TextTest, IsReadable) { ExpectReadable(); }

TEST_F(TextTest, IsReadableWithTheEffectsOpen) {
  auto* const fold = dynamic_cast<Fold*>(editor->findChildWithID("fx"));
  if (fold == nullptr) GTEST_SKIP() << "nothing to open";
  fold->setToggleState(true, juce::sendNotificationSync);
  ExpectReadable();
}

}  // namespace
}  // namespace audio::testing
