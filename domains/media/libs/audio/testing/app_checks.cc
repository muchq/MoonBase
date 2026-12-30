#include <gtest/gtest.h>

#include <algorithm>
#include <cstdlib>
#include <functional>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "domains/media/libs/audio/app/face.h"
#include "domains/media/libs/audio/app/icon.h"
#include "domains/media/libs/audio/testing/app_test.h"
#include "domains/media/libs/audio/testing/contrast.h"
#include "domains/media/libs/audio/ui/about.h"
#include "domains/media/libs/audio/ui/brand.h"

// What every synth has to do as an app, with no sound card or MIDI keyboard.
namespace audio::testing {
namespace {

// ------------------------------------------------------------------ MIDI to sound

// With something that hears what a synth would be sent.
class EarTest : public AppTest {
 protected:
  void SetUp() override {
    player.emplace(ear, keyboards, file.getFile(), std::make_unique<Outputs::Type>(outputs));
    Hear();
  }
  void TearDown() override { player.reset(); }

  // Since it was last asked.
  std::string Hear() {
    Listen(1);
    return std::exchange(ear.heard, {});
  }
  static std::string Said(const juce::MidiMessage& message) {
    return message.getDescription().toStdString() + "\n";
  }

  Ear ear;
};

TEST_F(AppTest, AKeyboardPluggedInBeforeOrAfterItOpensPlays) {
  EXPECT_EQ(Listen(), 0.0f);
  keyboards.Plug("Second");
  keyboards.Play("Second", On());
  EXPECT_GT(Listen(), 0.01f);
  keyboards.Play("Second", Off());
  EXPECT_TRUE(Ends());

  keyboards.names = {"First"};
  Launch();
  keyboards.Play("First", On());
  EXPECT_GT(Listen(), 0.01f);
}

TEST_F(AppTest, EveryKeyboardPlaysAtOnce) {
  keyboards.Plug("One");
  keyboards.Plug("Two");
  keyboards.Play("One", On(48));
  keyboards.Play("Two", On(52));
  EXPECT_TRUE(Held(48));
  EXPECT_TRUE(Held(52));
}

TEST_F(AppTest, UnpluggingAKeyboardLetsGoOfItsKeysAndItsPedal) {
  keyboards.Plug("One");
  keyboards.Play("One", On());
  Listen(1);
  keyboards.Unplug("One");
  EXPECT_FALSE(Held(48));
  EXPECT_TRUE(Ends());

  keyboards.Plug("One");
  keyboards.Play("One", Pedal(true));
  keyboards.Play("One", On());
  keyboards.Play("One", Off());
  EXPECT_GT(Listen(), 0.01f);
  keyboards.Unplug("One");
  EXPECT_TRUE(Ends());
  keyboards.Plug("One");
  keyboards.Play("One", On());
  EXPECT_GT(Listen(), 0.01f);  // Back again.
}

TEST_F(AppTest, LosingAKeyboardLeavesWhatTheRestHold) {
  for (const bool unplugged : {true, false}) {
    Launch();
    keyboards.names = {"One", "Two"};
    keyboards.on_change();
    keyboards.Play("One", On(48));
    keyboards.Play("Two", On(48));
    keyboards.Play("Two", On(52));
    player->keyboard().noteOn(1, 55, 0.8f);  // As the computer's keys do.
    Listen(1);
    if (unplugged) {
      keyboards.Unplug("Two");
    } else {
      player->SetInput("Two", false);
    }
    EXPECT_TRUE(Held(48));
    EXPECT_FALSE(Held(52));
    EXPECT_TRUE(Held(55));
    keyboards.Play("One", Off(48));
    player->keyboard().noteOff(1, 55, 0.0f);
    EXPECT_TRUE(Ends());
  }
}

TEST_F(EarTest, ANoteEndsWithTheLastKeyThatHoldsIt) {
  keyboards.Plug("One");
  keyboards.Plug("Two");
  keyboards.Play("One", On());
  keyboards.Play("Two", On());
  Hear();
  keyboards.Play("One", Off());
  EXPECT_EQ(Hear(), "");
  EXPECT_TRUE(Held(48));
  player->keyboard().noteOn(1, 48, 0.8f);
  Hear();
  keyboards.Play("Two", juce::MidiMessage::allNotesOff(1));  // As some do for the last key.
  EXPECT_EQ(Hear(), "");
  player->keyboard().noteOff(1, 48, 0.0f);
  EXPECT_EQ(Hear(), Said(Off()));
}

TEST_F(EarTest, ThePedalIsUpOnceEveryoneLetsGo) {
  keyboards.Plug("One");
  keyboards.Plug("Two");
  keyboards.Play("One", Pedal(true));
  keyboards.Play("Two", Pedal(true));
  EXPECT_EQ(Hear(), Said(Pedal(true)) + Said(Pedal(true)));
  keyboards.Play("One", Pedal(false));
  EXPECT_EQ(Hear(), "");
  keyboards.Play("One", Pedal(true));
  Hear();
  keyboards.Unplug("Two");
  EXPECT_EQ(Hear(), "");
  keyboards.Play("One", Pedal(false));
  EXPECT_EQ(Hear(), Said(Pedal(false)));
}

TEST_F(EarTest, UnpluggingAKeyboardResetsItsWheelsAndPedal) {
  const auto bend = [](int to) { return juce::MidiMessage::pitchWheel(1, to); };
  const auto wheel = [](int to) { return juce::MidiMessage::controllerEvent(1, 1, to); };
  for (const bool unplugged : {true, false}) {
    keyboards.names = {"One", "Two"};
    keyboards.on_change();
    for (const auto& message : {bend(9000), wheel(20), Pedal(true)}) keyboards.Play("One", message);
    Hear();
    if (unplugged) {
      keyboards.Unplug("One");
    } else {
      keyboards.Play("One", juce::MidiMessage::allControllersOff(1));
    }
    EXPECT_EQ(Hear(), Said(bend(8192)) + Said(wheel(0)) + Said(Pedal(false)));
  }

  // But the other's stay.
  keyboards.Play("Two", bend(10000));
  keyboards.Play("Two", wheel(30));
  Hear();
  keyboards.Unplug("One");
  EXPECT_EQ(Hear(), "");
  keyboards.Plug("One");
  keyboards.Play("One", bend(9000));
  keyboards.Play("One", wheel(20));
  Hear();
  keyboards.Unplug("One");
  EXPECT_EQ(Hear(), Said(bend(10000)) + Said(wheel(30)));
}

// Each calls from a thread of its own.
TEST_F(EarTest, TwoKeyboardsPlayedAtOnceLeaveNothingHeld) {
  keyboards.Plug("One");
  keyboards.Plug("Two");
  const auto play = [this](const char* name) {
    for (int i = 0; i < 200; ++i)
      for (const auto& message : {Pedal(true), On(), Off(), Pedal(false)})
        keyboards.Play(name, message);
  };
  std::thread one(play, "One"), two(play, "Two");
  one.join();
  two.join();
  EXPECT_FALSE(Held(48));
  EXPECT_TRUE(Hear().ends_with(Said(Pedal(false))));
}

TEST_F(EarTest, AWheelIsAsWhoMovedItLastHasIt) {
  const auto bend = [](int to) { return juce::MidiMessage::pitchWheel(1, to); };
  const auto wheel = [](int to) { return juce::MidiMessage::controllerEvent(1, 1, to); };
  for (const char* name : {"One", "Two", "Three"}) keyboards.Plug(name);
  keyboards.Play("One", bend(9000));
  keyboards.Play("Two", bend(9500));
  keyboards.Play("Three", bend(10000));
  keyboards.Play("Three", wheel(30));  // In another order.
  keyboards.Play("Two", wheel(20));
  keyboards.Play("One", wheel(10));
  Hear();
  keyboards.Unplug("Two");
  EXPECT_EQ(Hear(), "");
  keyboards.Unplug("Three");
  EXPECT_EQ(Hear(), Said(bend(9000)));
  keyboards.Unplug("One");
  EXPECT_EQ(Hear(), Said(bend(8192)) + Said(wheel(0)));
}

// As an interface with keys does.
TEST_F(EarTest, AKeyboardThatTakesTheOutputWithItLeavesNothingBent) {
  keyboards.Plug("One");
  keyboards.Play("One", juce::MidiMessage::pitchWheel(1, 9000));
  outputs.Become({});
  Settle();
  keyboards.Unplug("One");
  ear.heard.clear();
  outputs.Become({"Speakers"});
  Settle();
  EXPECT_EQ(Hear(), Said(juce::MidiMessage::allControllersOff(1)));
}

TEST_F(EarTest, AllSoundOffFromAKeyboardStopsEverything) {
  keyboards.Plug("One");
  keyboards.Plug("Two");
  keyboards.Play("Two", On());
  Hear();
  const auto panic = juce::MidiMessage::allSoundOff(1);
  keyboards.Play("One", panic);
  EXPECT_FALSE(Held(48));
  EXPECT_NE(Hear().find(Said(panic)), std::string::npos);
}

TEST_F(AppTest, AKeyboardThatGoesAndComesBackAtOncePlaysOn) {
  keyboards.Plug("One");
  keyboards.Play("One", On());
  keyboards.Replug("One");
  EXPECT_FALSE(Held(48));
  keyboards.Play("One", On(50));
  EXPECT_TRUE(Held(50));
}

TEST_F(AppTest, PluggingInAnotherLeavesWhatIsHeld) {
  keyboards.Plug("One");
  keyboards.Play("One", On());
  keyboards.Plug("Two");
  EXPECT_TRUE(Held(48));
}

TEST_F(AppTest, OneTurnedOffStaysOffAndTheRestPlay) {
  keyboards.Plug("One");
  keyboards.Plug("Two");
  keyboards.Play("One", On());
  player->SetInput("One", false);
  EXPECT_FALSE(Held(48));
  Launch();
  keyboards.Play("One", On());
  EXPECT_FALSE(Held(48));
  keyboards.Play("Two", On());
  EXPECT_TRUE(Held(48));
  keyboards.Unplug("One");
  keyboards.Plug("One");
  keyboards.Play("One", On(50));
  EXPECT_FALSE(Held(50));
  player->SetInput("One", true);
  keyboards.Play("One", On(50));
  EXPECT_TRUE(Held(50));
}

TEST_F(AppTest, OneThatIsBusySaysSoAndIsTriedAgain) {
  keyboards.busy = {"One"};
  keyboards.Plug("One");
  ASSERT_EQ(player->Inputs().size(), 1u);
  EXPECT_TRUE(player->Inputs()[0].on);
  EXPECT_FALSE(player->Inputs()[0].open);
  keyboards.busy = {};
  keyboards.on_change();
  EXPECT_TRUE(player->Inputs()[0].open);
}

TEST_F(AppTest, AllNotesOffFromAKeyboardIsSeenToo) {
  keyboards.Plug("One");
  keyboards.Play("One", On());
  keyboards.Play("One", juce::MidiMessage::allNotesOff(1));
  EXPECT_FALSE(Held(48));
  EXPECT_TRUE(Ends());
}

TEST_F(AppTest, PlaysWithNoMidiDevice) {
  player->keyboard().noteOn(1, 48, 0.8f);
  EXPECT_GT(Listen(), 0.01f);
}

// ------------------------------------------------------------------ outputs

TEST_F(AppTest, NeverOpensAnInput) {
  player->SetOutput("Headphones");
  player->SetBufferSize(128);
  outputs.Become({"Speakers"});
  Settle();
  EXPECT_EQ(outputs.inputs, "");
}

TEST_F(AppTest, PlaysThroughTheSystemsOutputUntilOneIsChosen) {
  EXPECT_EQ(player->Playing(), "Speakers");
  EXPECT_EQ(player->output(), "");
  player->SetOutput("Headphones");
  EXPECT_EQ(player->Playing(), "Headphones");
  outputs.opened.clear();
  Launch();
  EXPECT_EQ(outputs.opened, "Headphones");  // Without a blip from the other.
  player->SetOutput("");
  EXPECT_EQ(player->Playing(), "Speakers");
  Launch();
  EXPECT_EQ(player->Playing(), "Speakers");
}

TEST_F(AppTest, AnOutputThatGoesFallsBackAndComesBack) {
  player->SetOutput("Headphones");
  outputs.Become({"Speakers"});
  Settle();
  EXPECT_EQ(player->Playing(), "Speakers");
  EXPECT_EQ(player->output(), "Headphones");
  outputs.Become({"Speakers", "Headphones"});
  Settle();
  EXPECT_EQ(player->Playing(), "Headphones");

  outputs.names = {"Speakers"};
  Launch();
  EXPECT_EQ(player->Playing(), "Speakers");
  EXPECT_EQ(player->output(), "Headphones");
}

// Nothing says that it changes.
TEST_F(AppTest, FollowsTheSystemsOutput) {
  outputs.by_default = 1;
  player->Tick();
  EXPECT_EQ(player->Playing(), "Headphones");
  // And when the list changes first.
  outputs.Become({"Speakers", "Headphones", "Television"});
  Settle();
  outputs.by_default = 2;
  player->Tick();
  EXPECT_EQ(player->Playing(), "Television");
  player->SetOutput("Speakers");
  outputs.by_default = 1;
  player->Tick();
  EXPECT_EQ(player->Playing(), "Speakers");
}

// As one does on Linux when it is pulled out, and nothing says so.
TEST_F(AppTest, AnOutputThatStopsFallsBack) {
  player->SetOutput("Headphones");
  Listen(1);
  player->Tick();
  outputs.Die();
  outputs.broken = {"Headphones"};
  player->Tick();
  EXPECT_EQ(player->Playing(), "Speakers");
  Listen(1);
  player->Tick();

  outputs.Die();
  outputs.broken = {"Speakers", "Headphones"};
  player->Tick();
  EXPECT_EQ(player->Playing(), "");
}

TEST_F(AppTest, LeavesAnOutputThatPlays) {
  outputs.broken = {"Speakers"};
  Launch();
  EXPECT_EQ(player->Playing(), "Headphones");
  outputs.opened.clear();
  for (int i = 0; i < 4; ++i) {
    Listen(1);
    player->Tick();
  }
  EXPECT_EQ(outputs.opened, "");
}

TEST_F(AppTest, AnOutputPluggedInLaterPlays) {
  outputs.names = {};
  Launch();
  EXPECT_EQ(player->Playing(), "");
  outputs.Become({"Speakers"});
  Settle();
  EXPECT_EQ(player->Playing(), "Speakers");
  player->keyboard().noteOn(1, 48, 0.8f);
  EXPECT_GT(Listen(), 0.01f);
}

TEST_F(AppTest, AnOutputThatDoesNotOpenFallsBack) {
  outputs.broken = {"Headphones"};
  player->SetOutput("Headphones");
  EXPECT_EQ(player->Playing(), "Speakers");
  outputs.broken = {"Speakers", "Headphones"};
  Launch();
  EXPECT_EQ(player->Playing(), "");
}

TEST_F(AppTest, RemembersTheBufferSize) {
  EXPECT_EQ(player->BufferSize(), Outputs::kBlock);
  // Neither shorter than it can keep up with nor long enough to feel late.
  EXPECT_EQ(player->BufferSizes(), (std::vector{64, 128, 256, 512}));
  player->SetBufferSize(128);
  EXPECT_EQ(player->BufferSize(), 128);
  Launch();
  EXPECT_EQ(player->BufferSize(), 128);
}

// ------------------------------------------------------------------ the sound

TEST_F(AppTest, RemembersTheSound) {
  for (auto* parameter : synth->getParameters()) parameter->setValueNotifyingHost(0.25f);
  std::vector<float> before;
  for (auto* parameter : synth->getParameters()) before.push_back(parameter->getValue());
  Launch();
  std::vector<float> after;
  for (auto* parameter : synth->getParameters()) after.push_back(parameter->getValue());
  EXPECT_EQ(before, after);
}

// Or a crash would lose it.
TEST_F(AppTest, SavesTheSoundWhileItIsOpen) {
  auto& parameter = *synth->getParameters().getFirst();
  parameter.setValueNotifyingHost(1.0f);
  player->Tick();
  juce::MemoryBlock saved;
  synth->getStateInformation(saved);
  EXPECT_TRUE(file.getFile().loadFileAsString().contains(saved.toBase64Encoding()));
}

TEST_F(AppTest, OpensWithWhateverIsInTheFile) {
  std::vector<float> plain;
  for (auto* parameter : synth->getParameters()) plain.push_back(parameter->getValue());
  for (const char* rubbish : {"", "rubbish",
                              "<PROPERTIES><VALUE name=\"sound\" val=\"9.xx\"/>"
                              "<VALUE name=\"buffer\" val=\"-9\"/></PROPERTIES>"}) {
    Quit();
    file.getFile().replaceWithText(rubbish);
    Launch();
    std::vector<float> now;
    for (auto* parameter : synth->getParameters()) now.push_back(parameter->getValue());
    EXPECT_EQ(now, plain) << rubbish;
    EXPECT_EQ(player->Playing(), "Speakers") << rubbish;
  }
}

// ------------------------------------------------------------------ the window

class FaceTest : public AppTest {
 protected:
  inline static const juce::Rectangle<int> kRoom{4000, 4000};

  void SetUp() override {
    AppTest::SetUp();
    face = std::make_unique<Face>(*player, kRoom);
    face->keys().is_down = [this](const juce::KeyPress& key) {
      return key.getModifiers() == juce::ModifierKeys() &&
             down.contains(static_cast<char>(key.getKeyCode()));
    };
  }
  void TearDown() override { face.reset(); }

  void Hold(const std::set<char>& now) {
    const bool more = now.size() > down.size();
    down = now;
    face->keys().keyStateChanged(more, nullptr);
  }
  bool Press(char key) { return face->keys().keyPressed({key, 0, 0}, nullptr); }

  static std::vector<juce::Component*> Under(juce::Component& parent) {
    std::vector<juce::Component*> all;
    for (auto* child : parent.getChildren()) {
      all.push_back(child);
      for (auto* below : Under(*child)) all.push_back(below);
    }
    return all;
  }
  template <typename T = juce::Component>
  T& Find(const juce::String& id) {
    for (auto* component : Under(*face))
      if (auto* match = dynamic_cast<T*>(component);
          match != nullptr && component->getComponentID() == id)
        return *match;
    throw std::runtime_error("no component " + id.toStdString());
  }
  Settings& OpenSettings() {
    Find<Key>("app settings").onClick();
    return Find<Settings>("settings");
  }
  // Every item of a menu, with a tick by those that are ticked.
  static std::string Read(const juce::PopupMenu& menu) {
    std::string all;
    for (juce::PopupMenu::MenuItemIterator each(menu); each.next();) {
      const auto& item = each.getItem();
      if (!all.empty()) all += ", ";
      all += (item.isTicked ? "*" : "") + item.text.toStdString();
    }
    return all;
  }
  static void Choose(const juce::PopupMenu& menu, const juce::String& text) {
    for (juce::PopupMenu::MenuItemIterator each(menu); each.next();)
      if (each.getItem().text == text) return each.getItem().action();
    FAIL() << "no item " << text;
  }

  std::unique_ptr<Face> face;
  std::set<char> down;
};

TEST_F(FaceTest, TheComputersKeysPlay) {
  Hold({'a'});
  EXPECT_TRUE(Held(48));
  EXPECT_GT(Listen(), 0.01f);
  Hold({'a', 'w'});
  EXPECT_TRUE(Held(49));
  Hold({'w'});
  EXPECT_FALSE(Held(48));
  EXPECT_TRUE(Held(49));
  Hold({});
  EXPECT_TRUE(Ends());
  for (const char key : Keys::kTyped) EXPECT_TRUE(Press(key)) << key;  // Or a Mac beeps.
  EXPECT_FALSE(Press('q'));
}

TEST_F(FaceTest, AKeyHeldAsTheOctaveChangesIsLetGo) {
  Hold({'a'});
  EXPECT_TRUE(Press(Keys::kUp));  // Or a Mac beeps.
  Hold({'a', Keys::kUp});
  Hold({'a', Keys::kUp});  // One octave, however long it is held.
  EXPECT_EQ(face->keys().octave(), 60);
  EXPECT_TRUE(Held(48));
  Hold({});
  EXPECT_FALSE(Held(48));
  Hold({'a'});
  EXPECT_TRUE(Held(60));
  const auto tap = [&](char key) {
    for (int i = 0; i < 20; ++i) Hold({key}), Hold({});
  };
  tap(Keys::kDown);
  EXPECT_EQ(face->keys().octave(), Keys::kLowest);
  tap(Keys::kUp);
  // Every one of them is on the piano.
  EXPECT_LE(face->keys().octave() + static_cast<int>(Keys::kTyped.size()) - 1, Keys::kHighest);
}

TEST_F(FaceTest, TheMouseAndTheComputersKeysHoldANoteEach) {
  auto& piano = Find<juce::MidiKeyboardComponent>("piano");
  Hold({'a'});
  player->keyboard().noteOn(piano.getMidiChannel(), 48, 0.8f);
  player->keyboard().noteOff(piano.getMidiChannel(), 48, 0.0f);
  EXPECT_TRUE(Held(48));
  Hold({});
  EXPECT_FALSE(Held(48));
}

TEST_F(FaceTest, AnotherWindowGettingTheKeysLeavesNothingHeld) {
  Hold({'a', 'd'});
  face->keys().LetGo();
  EXPECT_FALSE(Held(48));
  EXPECT_FALSE(Held(52));
}

TEST_F(FaceTest, TypingDoesNotPlay) {
  juce::TextEditor typed;
  face->keys().focused = [&] { return &typed; };
  Hold({'a'});
  EXPECT_FALSE(Held(48));
  EXPECT_FALSE(Press('a'));
  EXPECT_FALSE(Press(Keys::kUp));
  Hold({Keys::kUp});
  EXPECT_EQ(face->keys().octave(), 48);
  Hold({});
  face->keys().focused = [&] { return face.get(); };
  Hold({'a'});
  EXPECT_TRUE(Held(48));
}

TEST_F(FaceTest, ThePianoPlaysAndShowsWhatIsPlayed) {
  auto& piano = Find<juce::MidiKeyboardComponent>("piano");
  EXPECT_EQ(piano.getRangeStart(), Keys::kLowest);
  EXPECT_EQ(piano.getRangeEnd(), Keys::kHighest);
  // All of it is there, with no scrolling.
  EXPECT_NEAR(piano.getRectangleForKey(Keys::kHighest).getRight(),
              static_cast<float>(piano.getWidth()), 1.0f);
  const auto quiet = piano.createComponentSnapshot(piano.getLocalBounds());
  player->keyboard().noteOn(1, 60, 1.0f);
  const auto lit = piano.createComponentSnapshot(piano.getLocalBounds());
  const auto at = piano.getRectangleForKey(60).toNearestInt().getCentre();
  EXPECT_NE(quiet.getPixelAt(at.x, at.y), lit.getPixelAt(at.x, at.y));
}

TEST_F(FaceTest, AllOfItIsOnTheGrid) {
  for (auto* each : Under(face->keys())) {
    const auto area = each->getBounds();
    for (const int edge : {area.getX(), area.getY(), area.getRight(), area.getBottom()})
      EXPECT_EQ(edge % look::kGrid, 0) << each->getComponentID();
  }
}

TEST_F(FaceTest, FitsASmallScreen) {
  const auto whole = face->getBounds();
  EXPECT_EQ(whole.getWidth(), face->editor().getWidth());
  EXPECT_EQ(whole.getHeight(), face->editor().getHeight() + Keys::kHeight);
  const juce::Rectangle<int> room{1200, 700};
  face.reset();  // A synth has one editor at a time.
  Face small(*player, room);
  EXPECT_LE(small.getWidth(), room.getWidth());
  EXPECT_LE(small.getHeight(), room.getHeight());
  // All of it, still in shape.
  EXPECT_NEAR(static_cast<float>(small.getWidth()) / static_cast<float>(small.getHeight()),
              static_cast<float>(whole.getWidth()) / static_cast<float>(whole.getHeight()), 0.01f);
  EXPECT_EQ(small.getLocalArea(&small.keys(), small.keys().getLocalBounds()).getBottom(),
            small.getHeight());
}

TEST_F(FaceTest, SettingsChooseTheOutput) {
  auto& settings = OpenSettings();
  EXPECT_EQ(Read(settings.Outputs()), "*System output, Speakers, Headphones");
  EXPECT_TRUE(settings.Status().contains("Speakers")) << settings.Status();
  Choose(settings.Outputs(), "Headphones");
  EXPECT_EQ(Read(settings.Outputs()), "System output, Speakers, *Headphones");
  EXPECT_EQ(player->Playing(), "Headphones");
  outputs.Become({});
  Settle();
  EXPECT_EQ(Read(settings.Outputs()), "System output, *Headphones (not connected)");
  EXPECT_EQ(settings.Status(), "No sound output. Connect one, or choose another.");
}

TEST_F(FaceTest, SettingsChooseTheBuffer) {
  auto& settings = OpenSettings();
  EXPECT_EQ(Read(settings.Buffers()),
            "64 samples (1.3 ms), 128 samples (2.7 ms), 256 samples (5.3 ms), "
            "*512 samples (10.7 ms)");
  Choose(settings.Buffers(), "128 samples (2.7 ms)");
  EXPECT_EQ(player->BufferSize(), 128);
}

TEST_F(FaceTest, SettingsChooseTheInputs) {
  auto& settings = OpenSettings();
  EXPECT_EQ(Read(settings.Inputs()), "None connected");
  keyboards.Plug("One");
  keyboards.busy = {"Two"};
  keyboards.Plug("Two");
  EXPECT_EQ(Read(settings.Inputs()), "*One, *Two (in use by another app)");
  Choose(settings.Inputs(), "One");
  EXPECT_EQ(Read(settings.Inputs()), "One, *Two (in use by another app)");
  EXPECT_FALSE(player->Inputs()[0].on);
}

// They go on and off together, as a player has nothing else to tell them by.
TEST_F(FaceTest, SettingsSayHowManyShareAName) {
  auto& settings = OpenSettings();
  keyboards.busy = {"One#2"};
  keyboards.names = {"One", "One#2", "One#3"};
  keyboards.on_change();
  EXPECT_EQ(Read(settings.Inputs()), "*One (3 connected, 1 in use by another app)");
  Choose(settings.Inputs(), "One (3 connected, 1 in use by another app)");
  EXPECT_EQ(Read(settings.Inputs()), "One (3 connected)");
  keyboards.busy = {};
  Choose(settings.Inputs(), "One (3 connected)");
  EXPECT_EQ(Read(settings.Inputs()), "*One (3 connected)");
}

TEST_F(FaceTest, SettingsReadOnTheirCards) {
  auto& settings = OpenSettings();
  const auto theme = face->editor().backdrop().theme();
  settings.words = false;
  settings.removeAllChildren();
  const auto picture = settings.createComponentSnapshot(settings.getLocalBounds());
  for (const auto& area : settings.Words()) {
    EXPECT_GE(area.getHeight(), 3 * look::kGrid);
    const auto holds = [&](const auto& card) { return card.contains(area); };
    EXPECT_TRUE(holds(settings.layout().window) ||
                std::ranges::any_of(settings.layout().cards, holds));
    EXPECT_GE(LeastContrast(picture, area, theme.ink), 4.5f) << area.toString();
  }
}

TEST_F(FaceTest, TheKeysOnTheScreenRead) {
  auto& piano = Find<juce::MidiKeyboardComponent>("piano");
  const auto& theme = face->editor().backdrop().theme();
  for (const bool black : {false, true}) {
    const auto [key, name] = Keys::ColoursOf(theme, black, false);
    EXPECT_GE(Contrast(key, name), 4.5f);
    const auto [lit, over] = Keys::ColoursOf(theme, black, true);
    EXPECT_GE(Contrast(lit, over), 4.5f);
    EXPECT_GE(Contrast(lit, key), 1.5f);
  }
  EXPECT_FALSE(piano.getWantsKeyboardFocus());  // Or a click on it would take the keys away.
}

TEST_F(FaceTest, TheSettingsStillFollowAfterTheyAreClosedAndOpened) {
  auto& settings = OpenSettings();
  settings.Close();
  keyboards.Plug("One");
  EXPECT_EQ(Read(OpenSettings().Inputs()), "*One");
}

// ------------------------------------------------------------------ the icon

TEST_F(FaceTest, TheIconIsUpToDate) {
  const std::vector<std::pair<const char*, int>> kinds{{"ic07", 128}, {"ic08", 256}, {"ic09", 512}};
  juce::MemoryOutputStream pictures;
  for (const auto& [kind, size] : kinds) {
    juce::MemoryOutputStream png;
    juce::PNGImageFormat().writeImageToStream(IconOf(face->editor(), size), png);
    pictures.write(kind, 4);
    pictures.writeIntBigEndian(static_cast<int>(png.getDataSize()) + 8);
    pictures << png.getMemoryBlock();
  }
  if (const char* const dir = std::getenv("TEST_UNDECLARED_OUTPUTS_DIR")) {
    juce::FileOutputStream out(juce::File(dir).getChildFile("icon.icns"));
    out.write("icns", 4);
    out.writeIntBigEndian(static_cast<int>(pictures.getDataSize()) + 8);
    out << pictures.getMemoryBlock();
    juce::FileOutputStream png(juce::File(dir).getChildFile("icon.png"));
    juce::PNGImageFormat().writeImageToStream(IconOf(face->editor(), 512), png);
    juce::FileOutputStream window(juce::File(dir).getChildFile("app.png"));
    juce::PNGImageFormat().writeImageToStream(
        face->createComponentSnapshot(face->getLocalBounds(), true, 2.0f), window);
    OpenSettings();
    juce::FileOutputStream settings(juce::File(dir).getChildFile("settings.png"));
    juce::PNGImageFormat().writeImageToStream(
        face->createComponentSnapshot(face->getLocalBounds(), true, 2.0f), settings);
  }
  const juce::String advice = "Copy icon.icns from test.outputs to docs/";
  juce::FileInputStream kept(
      juce::File::getCurrentWorkingDirectory().getChildFile(std::getenv("ICON")));
  ASSERT_TRUE(kept.openedOk()) << advice;
  char kind[5] = {};
  kept.read(kind, 4);
  ASSERT_STREQ(kind, "icns");
  ASSERT_EQ(kept.readIntBigEndian(), kept.getTotalLength());
  for (const auto& [expected, size] : kinds) {
    kept.read(kind, 4);
    ASSERT_STREQ(kind, expected) << advice;
    juce::MemoryBlock png;
    kept.readIntoMemoryBlock(png, kept.readIntBigEndian() - 8);
    const auto was = juce::ImageFileFormat::loadFrom(png.getData(), png.getSize());
    const auto now = IconOf(face->editor(), size);
    ASSERT_EQ(was.getBounds(), now.getBounds()) << advice;
    int changed = 0;
    for (int y = 0; y < size; ++y)
      for (int x = 0; x < size; ++x) {
        const auto a = was.getPixelAt(x, y), b = now.getPixelAt(x, y);
        // Another compiler changes a pixel here and there.
        changed += std::abs(a.getAlpha() - b.getAlpha()) > 8 ||
                   (a.getAlpha() > 8 && (std::abs(a.getRed() - b.getRed()) > 8 ||
                                         std::abs(a.getGreen() - b.getGreen()) > 8 ||
                                         std::abs(a.getBlue() - b.getBlue()) > 8));
      }
    EXPECT_LE(changed, size * size / 100) << "pixels look different. " << advice;
  }
  EXPECT_TRUE(kept.isExhausted());
}

}  // namespace
}  // namespace audio::testing
