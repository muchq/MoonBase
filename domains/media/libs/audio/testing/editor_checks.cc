#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <cstdlib>
#include <functional>
#include <map>
#include <string>
#include <tuple>
#include <vector>

#include "domains/media/libs/audio/testing/editor_test.h"
#include "domains/media/libs/audio/ui/brand.h"
#include "domains/media/libs/audio/ui/controls.h"
#include "domains/media/libs/audio/ui/editor.h"
#include "domains/media/libs/audio/ui/look.h"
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
  Sheet& Open(const juce::String& item) const {
    for (const auto& each : Items(More()))
      if (each.text.startsWith(item)) each.action();
    return Find<Sheet>("sheet");
  }
  juce::String Text() const { return Find<juce::TextEditor>("sheet text").getText(); }
  bool Showing() const {
    return std::ranges::any_of(Descendants(), [](const juce::Component* each) {
      return dynamic_cast<const Sheet*>(each) != nullptr;
    });
  }
};

TEST_F(SheetTest, AboutSaysWhatToReport) {
  EXPECT_FALSE(Showing());
  EXPECT_NE(Find<juce::Button>("more").onClick, nullptr);
  Close();
  for (const auto& [type, format] :
       {std::pair{juce::AudioProcessor::wrapperType_VST3, "VST3"},
        std::pair{juce::AudioProcessor::wrapperType_AudioUnit, "Audio Unit"}}) {
    juce::AudioProcessor::setTypeOfNextNewPlugin(type);
    plugin.reset(createPluginFilter());
    juce::AudioProcessor::setTypeOfNextNewPlugin(juce::AudioProcessor::wrapperType_Undefined);
    editor.reset(plugin->createEditorAndMakeActive());
    Open("About " + plugin->getName());
    EXPECT_EQ(Find<juce::Label>("sheet title").getText(), plugin->getName());
    EXPECT_TRUE(Text().startsWith("Version " + ThisProduct().version + ", " + format + "\n"))
        << Text();
    Close();
  }
}

TEST_F(SheetTest, AboutHasTheChangelog) {
  Open("About");
  const auto changes = juce::StringArray::fromLines(ThisProduct().changes);
  int versions = 0, entries = 0;
  for (const auto& line : changes) {
    if (line.startsWith("## ")) {
      ++versions;
      EXPECT_TRUE(Text().contains("\n" + line.substring(3) + "\n")) << line;
    } else if (line.startsWith("- ")) {
      ++entries;
      EXPECT_TRUE(Text().contains(line.substring(2))) << line;
    }
  }
  EXPECT_GT(versions, 0);
  EXPECT_GT(entries, 0);
  EXPECT_FALSE(Text().contains("#")) << "Markdown";
}

TEST_F(SheetTest, LicensesHaveTheTermsOfEverythingInIt) {
  Open("Licenses");
  const auto notices = Notices();
  EXPECT_GT(notices.size(), 10u);
  const auto shown = Text().removeCharacters("\r");
  for (const auto& notice : notices) {
    EXPECT_TRUE(shown.contains(notice.name)) << notice.name;
    EXPECT_FALSE(notice.text.trim().isEmpty()) << notice.name;
    EXPECT_TRUE(shown.contains(notice.text.removeCharacters("\r"))) << notice.name;
  }
}

TEST_F(SheetTest, ItClosesInThreeWaysAndOpensAgain) {
  const juce::KeyPress escape(juce::KeyPress::escapeKey);
  const auto reopen = [&]() -> Sheet& {
    auto& sheet = Open("Licenses");
    EXPECT_TRUE(Showing());
    return sheet;
  };
  EXPECT_TRUE(reopen().keyPressed(escape));
  EXPECT_FALSE(Showing());
  reopen();
  // With the text in focus, which passes on what it has no use for.
  EXPECT_FALSE(Find<juce::TextEditor>("sheet text").keyPressed(escape));
  Find<juce::Button>("sheet close").onClick();
  EXPECT_FALSE(Showing());
  auto& sheet = reopen();
  sheet.mouseDown(Mouse(sheet, sheet.Card().getCentre().toFloat()));
  EXPECT_TRUE(Showing()) << "A click on the card isn't outside it";
  sheet.mouseDown(Mouse(sheet, {2.0f, 2.0f}));
  EXPECT_FALSE(Showing());
}

TEST_F(SheetTest, ItLeavesOtherKeysToTheHost) {
  auto& sheet = Open("About");
  EXPECT_FALSE(sheet.keyPressed(juce::KeyPress(juce::KeyPress::spaceKey)));
  EXPECT_FALSE(Find<juce::TextEditor>("sheet text")
                   .keyPressed(juce::KeyPress(juce::KeyPress::spaceKey, {}, ' ')));
  EXPECT_TRUE(Showing());
}

TEST_F(SheetTest, ItCoversTheEditorOnTheGridAndReads) {
  auto& sheet = Open("About");
  EXPECT_EQ(sheet.getBounds(), editor->getLocalBounds());
  EXPECT_EQ(editor->getChildren().getLast(), &sheet) << "Something is over it";
  const auto card = sheet.Card();
  std::vector<juce::Rectangle<int>> all{card};
  for (auto* child : sheet.getChildren()) {
    EXPECT_TRUE(card.contains(child->getBounds())) << child->getComponentID();
    for (auto* other : sheet.getChildren())
      EXPECT_TRUE(other == child || !other->getBounds().intersects(child->getBounds()))
          << child->getComponentID() << " overlaps " << other->getComponentID();
    all.push_back(child->getBounds());
  }
  for (const auto& area : all) {
    EXPECT_FALSE(area.isEmpty());
    for (const int edge : {area.getX(), area.getY(), area.getRight(), area.getBottom()})
      EXPECT_EQ(edge % look::kGrid, 0) << area.toString();
  }
  EXPECT_TRUE(sheet.getLocalBounds().reduced(look::kGrid).contains(card)) << "Nowhere to click";

  const auto text = Find("sheet text").getBounds();
  EXPECT_GT(Pixels(Picture(*editor, 2.0f).getClippedImage(text * 2), Theme().ink), 500);
  for (auto* child : sheet.getChildren()) child->setVisible(false);
  EXPECT_GE(LeastContrast(Picture(*editor), text, Theme().ink), 7.0f);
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

TEST_F(SheetTest, SaveItsPictures) {
  const char* const dir = std::getenv("TEST_UNDECLARED_OUTPUTS_DIR");
  if (dir == nullptr) GTEST_SKIP() << "nowhere to put them";
  for (const char* item : {"About", "Licenses"}) {
    Open(item);
    juce::FileOutputStream out(juce::File(dir).getChildFile(juce::String(item) + ".png"));
    EXPECT_TRUE(juce::PNGImageFormat().writeImageToStream(Picture(*editor, 2.0f), out));
  }
}

TEST_F(EditorTest, EverythingSitsOnTheGrid) {
  const auto on_grid = [](int length) { return length % look::kGrid == 0; };
  EXPECT_TRUE(on_grid(editor->getWidth()) && on_grid(editor->getHeight()));
  ASSERT_FALSE(Descendants().empty());
  for (auto* component : Descendants()) {
    const auto bounds =
        editor->getLocalArea(component->getParentComponent(), component->getBounds());
    EXPECT_TRUE(on_grid(bounds.getX()) && on_grid(bounds.getY()) && on_grid(bounds.getWidth()) &&
                on_grid(bounds.getHeight()))
        << component->getComponentID() << " " << bounds.toString();
    EXPECT_FALSE(bounds.isEmpty()) << component->getComponentID();
    EXPECT_TRUE(editor->getLocalBounds().contains(bounds)) << component->getComponentID();
    for (auto* sibling : component->getParentComponent()->getChildren())
      EXPECT_TRUE(sibling == component || !sibling->isVisible() || !component->isVisible() ||
                  !sibling->getBounds().intersects(component->getBounds()))
          << component->getComponentID() << " overlaps " << sibling->getComponentID();
  }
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
    edges.push_back(child->getWidth() - edges.front());
    std::vector<int> gaps;  // After each control, in cells.
    for (size_t i = 1; i < edges.size(); i += 2)
      gaps.push_back((edges[i + 1] - edges[i]) / look::kGrid);
    const auto [least, most] = std::ranges::minmax(gaps);
    EXPECT_GE(least, 0) << child->getBounds().toString();
    EXPECT_LE(most - least, 1) << child->getBounds().toString();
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

TEST_F(EditorTest, TextIsReadable) {
  // Where names, readings and titles go, by what is drawn there.
  std::vector<juce::Rectangle<int>> names, readings, titles, marks;
  std::vector<SourceView> sources;
  const auto line = [](juce::Rectangle<int> row) {  // The letters, in the middle of it.
    return row.withSizeKeepingCentre(row.getWidth(), 2 * look::kGrid);
  };
  for (auto* component : Descendants()) {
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

}  // namespace
}  // namespace audio::testing
