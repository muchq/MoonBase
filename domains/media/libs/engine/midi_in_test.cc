#include "domains/media/libs/engine/midi_in.h"

#include <gtest/gtest.h>

#include <array>
#include <atomic>
#include <bitset>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "domains/media/libs/engine/testing/devices.h"

namespace engine {
namespace {

using Message = juce::MidiMessage;

class MidiInTest : public ::testing::Test {
 protected:
  MidiInTest() { in.emplace(keyboards, juce::StringArray(), To(heard), &received); }

  static std::string Said(const Message& message) {
    return message.getDescription().toStdString() + "\n";
  }
  static MidiIn::Send To(std::string& heard) {
    return [&heard](const Message& message) { heard += Said(message); };
  }
  // Since it was last asked.
  std::string Hear() { return std::exchange(heard, {}); }

  // Whether anything holds it.
  bool Held(int note) { return in->keyboard().isNoteOnForChannels(0xffff, note); }

  static Message On(int note = 48) { return Message::noteOn(1, note, juce::uint8{100}); }
  static Message Off(int note = 48) { return Message::noteOff(1, note); }
  static Message Pedal(bool down) { return Message::controllerEvent(1, 64, down ? 127 : 0); }
  static Message Bend(int to) { return Message::pitchWheel(1, to); }
  static Message Wheel(int to) { return Message::controllerEvent(1, 1, to); }

  const juce::ScopedJuceInitialiser_GUI juce_;
  std::string heard;
  std::atomic<bool> received = false;
  testing::Keyboards keyboards;
  std::optional<MidiIn> in;
};

TEST_F(MidiInTest, EveryKeyboardPlaysAtOnce) {
  keyboards.Plug("One");
  keyboards.Plug("Two");
  keyboards.Play("One", On(48));
  keyboards.Play("Two", On(52));
  EXPECT_EQ(Hear(), Said(On(48)) + Said(On(52)));
  EXPECT_TRUE(Held(48));
  EXPECT_TRUE(Held(52));
}

TEST_F(MidiInTest, SaysOnceThatSomethingCame) {
  keyboards.Plug("One");
  EXPECT_FALSE(received.exchange(false));
  for (const auto& message : {On(48), Off(48), Wheel(20)}) {
    keyboards.Play("One", message);
    EXPECT_TRUE(received.exchange(false));
    EXPECT_FALSE(received.exchange(false));
  }
  for (const auto& message : {Message::midiClock(), Message(0xfe)}) {  // Many send these for ever.
    keyboards.Play("One", message);
    EXPECT_FALSE(received.exchange(false));
  }
}

TEST_F(MidiInTest, ANoteEndsWithTheLastKeyThatHoldsIt) {
  keyboards.Plug("One");
  keyboards.Plug("Two");
  keyboards.Play("One", On());
  keyboards.Play("Two", On());
  Hear();
  keyboards.Play("One", Off());
  EXPECT_EQ(Hear(), "");
  EXPECT_TRUE(Held(48));
  in->keyboard().noteOn(1, 48, 0.8f);
  Hear();
  keyboards.Play("Two", Message::allNotesOff(1));  // As some do for the last key.
  EXPECT_EQ(Hear(), "");
  in->keyboard().noteOff(1, 48, 0.0f);
  EXPECT_EQ(Hear(), Said(Off()));
}

TEST_F(MidiInTest, ThePedalIsUpOnceEveryoneLetsGo) {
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

TEST_F(MidiInTest, UnpluggingAKeyboardResetsItsWheelsAndPedal) {
  for (const bool unplugged : {true, false}) {
    keyboards.names = {"One", "Two"};
    keyboards.on_change();
    for (const auto& message : {Bend(9000), Wheel(20), Pedal(true)}) keyboards.Play("One", message);
    Hear();
    if (unplugged) {
      keyboards.Unplug("One");
    } else {
      keyboards.Play("One", Message::allControllersOff(1));
    }
    EXPECT_EQ(Hear(), Said(Bend(8192)) + Said(Wheel(0)) + Said(Pedal(false)));
  }

  // But the other's stay.
  keyboards.Play("Two", Bend(10000));
  keyboards.Play("Two", Wheel(30));
  Hear();
  keyboards.Unplug("One");
  EXPECT_EQ(Hear(), "");
  keyboards.Plug("One");
  keyboards.Play("One", Bend(9000));
  keyboards.Play("One", Wheel(20));
  Hear();
  keyboards.Unplug("One");
  EXPECT_EQ(Hear(), Said(Bend(10000)) + Said(Wheel(30)));
}

TEST_F(MidiInTest, AWheelIsAsWhoMovedItLastHasIt) {
  for (const char* name : {"One", "Two", "Three"}) keyboards.Plug(name);
  keyboards.Play("One", Bend(9000));
  keyboards.Play("Two", Bend(9500));
  keyboards.Play("Three", Bend(10000));
  keyboards.Play("Three", Wheel(30));  // In another order.
  keyboards.Play("Two", Wheel(20));
  keyboards.Play("One", Wheel(10));
  Hear();
  keyboards.Unplug("Two");
  EXPECT_EQ(Hear(), "");
  keyboards.Unplug("Three");
  EXPECT_EQ(Hear(), Said(Bend(9000)));
  keyboards.Unplug("One");
  EXPECT_EQ(Hear(), Said(Bend(8192)) + Said(Wheel(0)));
}

// Each calls from a thread of its own.
TEST_F(MidiInTest, TwoKeyboardsPlayedAtOnceLeaveNothingHeld) {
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

TEST_F(MidiInTest, AllSoundOffFromAKeyboardStopsEverything) {
  keyboards.Plug("One");
  keyboards.Plug("Two");
  keyboards.Play("Two", On());
  Hear();
  const auto panic = Message::allSoundOff(1);
  keyboards.Play("One", panic);
  EXPECT_FALSE(Held(48));
  EXPECT_NE(Hear().find(Said(panic)), std::string::npos);
}

TEST_F(MidiInTest, AKeyboardThatGoesAndComesBackAtOncePlaysOn) {
  keyboards.Plug("One");
  keyboards.Play("One", On());
  keyboards.Replug("One");
  EXPECT_FALSE(Held(48));
  keyboards.Play("One", On(50));
  EXPECT_TRUE(Held(50));
}

TEST_F(MidiInTest, PluggingInAnotherLeavesWhatIsHeld) {
  keyboards.Plug("One");
  keyboards.Play("One", On());
  keyboards.Plug("Two");
  EXPECT_TRUE(Held(48));
}

TEST_F(MidiInTest, OneThatIsBusySaysSoAndIsTriedAgain) {
  keyboards.busy = {"One"};
  keyboards.Plug("One");
  EXPECT_EQ(in->Inputs(), (std::vector<Input>{{"One", true, 1, 0}}));
  keyboards.busy = {};
  keyboards.on_change();
  EXPECT_EQ(in->Inputs(), (std::vector<Input>{{"One", true, 1, 1}}));
}

TEST_F(MidiInTest, OnlyThoseTurnedOffAreOff) {
  keyboards.names = {"One", "Two"};
  in.reset();
  in.emplace(keyboards, juce::StringArray{"One"}, To(heard), &received);
  EXPECT_EQ(in->Inputs(), (std::vector<Input>{{"One", false, 1, 0}, {"Two", true, 1, 1}}));
  keyboards.Play("Two", On());
  in->TurnOff({"Two"});
  EXPECT_FALSE(Held(48));
  EXPECT_EQ(in->Inputs(), (std::vector<Input>{{"One", true, 1, 1}, {"Two", false, 1, 0}}));
}

// Or a plug-in that tells channels apart would keep the pedal from the notes.
TEST_F(MidiInTest, EverythingIsOnOneChannelWhateverTheKeyboardsIs) {
  keyboards.Plug("One");
  auto on = On(), pedal = Pedal(true), bend = Bend(9000);
  for (auto* const message : {&on, &pedal, &bend}) {
    message->setChannel(5);
    keyboards.Play("One", *message);
  }
  EXPECT_EQ(Hear(), Said(On()) + Said(Pedal(true)) + Said(Bend(9000)));
}

TEST_F(MidiInTest, SaysWhenEachCame) {
  double at = 0.0;
  in->SendTo([&](const Message& message) { at = message.getTimeStamp(); });
  keyboards.Plug("One");
  const auto now = [] { return juce::Time::getMillisecondCounterHiRes() * 0.001; };
  const double before = now();
  keyboards.Play("One", On());
  EXPECT_GE(at, before);
  EXPECT_LE(at, now());
}

TEST_F(MidiInTest, NothingStaysHeldOnTheInstrumentItLeaves) {
  keyboards.Plug("One");
  for (const auto& message : {On(48), On(52), On(55), Off(52), Pedal(true), Wheel(20), Bend(9000)})
    keyboards.Play("One", message);
  Hear();
  std::string next;
  in->SendTo(To(next));
  EXPECT_EQ(Hear(),
            Said(Off(48)) + Said(Off(55)) + Said(Pedal(false)) + Said(Wheel(0)) + Said(Bend(8192)));
  EXPECT_EQ(next, "");
  keyboards.Play("One", On(60));
  EXPECT_EQ(Hear(), "");
  EXPECT_EQ(next, Said(On(60)));
}

// What was held before says nothing about the instrument that plays now.
TEST_F(MidiInTest, WhatIsHeldFromBeforeTheSwitchHoldsNothingOnTheNextInstrument) {
  keyboards.Plug("One");
  keyboards.Plug("Two");
  for (const auto& message : {On(), Pedal(true), Bend(9000)}) keyboards.Play("One", message);
  std::string next;
  in->SendTo(To(next));
  for (const auto& message : {On(), Off(), Pedal(true), Pedal(false)})
    keyboards.Play("Two", message);
  EXPECT_EQ(std::exchange(next, {}),
            Said(On()) + Said(Off()) + Said(Pedal(true)) + Said(Pedal(false)));
  keyboards.Play("Two", Bend(10000));
  keyboards.Unplug("Two");
  EXPECT_EQ(std::exchange(next, {}), Said(Bend(10000)) + Said(Bend(8192)));
  // And letting go of it doesn't end what another holds now.
  in->keyboard().noteOn(1, 48, 0.8f);
  next.clear();
  keyboards.Play("One", Off());
  EXPECT_EQ(next, "");
  in->keyboard().noteOff(1, 48, 0.0f);
  EXPECT_EQ(next, Said(Off()));
}

TEST_F(MidiInTest, NothingStaysHeldWhenItLeavesAsKeysArePressed) {
  keyboards.Plug("One");
  std::array<std::bitset<128>, 200> held;  // On each instrument.
  std::atomic<bool> begun = false, done = false;
  in->SendTo([&](const Message&) { begun = true; });
  std::thread playing([&] {
    for (int note = 0; !done; note = (note + 1) % 128) keyboards.Play("One", On(note));
  });
  while (!begun) std::this_thread::yield();
  for (auto& notes : held) {
    in->SendTo([&notes](const Message& message) {
      if (message.isNoteOnOrOff())
        notes[static_cast<size_t>(message.getNoteNumber())] = message.isNoteOn();
    });
    std::this_thread::yield();
  }
  in->SendTo([](const Message&) {});
  done = true;
  playing.join();
  for (const auto& notes : held) EXPECT_TRUE(notes.none());
}

}  // namespace
}  // namespace engine
