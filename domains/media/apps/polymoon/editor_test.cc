#include "domains/media/libs/audio/testing/editor_test.h"

#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <cstdlib>
#include <iterator>
#include <map>
#include <set>
#include <vector>

#include "domains/media/libs/audio/ui/brand.h"
#include "domains/media/libs/audio/ui/controls.h"
#include "domains/media/libs/audio/ui/look.h"
#include "domains/media/libs/audio/ui/space.h"

namespace polymoon {
namespace {

using audio::testing::EditorTest;

TEST_F(EditorTest, TheHintNamesEverySource) {
  EXPECT_EQ(Find<juce::Label>("hint").getText(),
            "Drag LFO, Envelope 1, Envelope 2, Velocity or Mod Wheel onto a knob to move it");
}

class MoonsTest : public EditorTest {
 protected:
  MoonsTest() { plugin->prepareToPlay(48000, 2400); }

  void Play(int samples, const juce::MidiBuffer& notes = {}) {
    juce::AudioBuffer<float> audio(2, samples);
    juce::MidiBuffer midi(notes);
    plugin->processBlock(audio, midi);
  }
  static juce::MidiBuffer Only(const juce::MidiMessage& message) {
    juce::MidiBuffer midi;
    midi.addEvent(message, 0);
    return midi;
  }
  // How much of the sky the moons cover.
  int Covered() const {
    const auto now = Picture(scene, 2.0f);
    int count = 0;
    for (int y = 0; y < now.getHeight(); ++y)
      for (int x = 0; x < now.getWidth(); ++x)
        count += now.getPixelAt(x, y) != none.getPixelAt(x, y);
    return count;
  }

  juce::Component& scene = Find("scene");
  const juce::Image none = Picture(scene, 2.0f);
};

TEST_F(MoonsTest, OneIsOutForEachNoteAndTheyKeepApart) {
  int before = 0, one = 0;
  for (int note : {60, 64, 67}) {
    Play(1, Only(juce::MidiMessage::noteOn(1, note, juce::uint8{100})));  // They hardly move.
    const int now = Covered();
    if (one == 0) one = now;
    EXPECT_GT(now - before, one / 2) << note;
    before = now;
  }
  EXPECT_GT(one, 50);
  Play(1, Only(juce::MidiMessage::allSoundOff(1)));
  EXPECT_EQ(Covered(), 0);
}

TEST_F(MoonsTest, OnePassesBehindThePlanetAndThenInFront) {
  Parameter("rate").setValueNotifyingHost(1.0f);  // 20 Hz.
  Play(1800);
  Play(1, Only(juce::MidiMessage::noteOn(1, 60, juce::uint8{100})));
  EXPECT_EQ(Covered(), 0);
  Play(1200);
  EXPECT_GT(Covered(), 50);
}

TEST_F(EditorTest, TheWidthIsGrayUntilEitherOscillatorIsAPulse) {
  auto& width = *Find("width").getParentComponent();
  Parameter("width").setValueNotifyingHost(0.5f);
  const auto blue = [&] { return Pixels(Picture(width), Theme().blue); };
  EXPECT_EQ(blue(), 0);
  for (const char* wave : {"wave", "wave_2"}) {
    Parameter(wave).setValueNotifyingHost(0.5f);  // Pulse.
    EXPECT_GT(blue(), 50) << wave;
    Parameter(wave).setValueNotifyingHost(0.0f);  // Saw.
    EXPECT_EQ(blue(), 0) << wave;
  }
}

TEST_F(EditorTest, EveryChoiceButASwitchIsADropdown) {
  EXPECT_EQ(Dropdowns(),
            (std::vector<juce::String>{"wave", "wave_2", "unison", "filter_type", "filter_slope",
                                       "shape", "sync", "delay_sync"}));
}

// By colour: a source's own, and the rest in turn, so that none is like the one beside it.
TEST_F(EditorTest, EachCardsKnobsAreAPlanetOfItsOwn) {
  std::map<juce::Component*, juce::uint32> caps;
  for (auto* component : Descendants()) {
    auto* const dial = dynamic_cast<audio::look::Dial*>(component);
    if (dial == nullptr) continue;
    auto* const card = dial->findParentComponentOfClass<audio::Section>();
    EXPECT_TRUE(dial->cap.isOpaque()) << dial->getComponentID();
    EXPECT_EQ(caps.try_emplace(card, dial->cap.getARGB()).first->second, dial->cap.getARGB())
        << dial->getComponentID();
  }
  EXPECT_EQ(caps.size(), 11u);
  std::set<juce::uint32> sounds, effects;
  for (const auto& [card, cap] : caps)
    EXPECT_TRUE((card == Find("delay_on").getParentComponent() ||
                         card == Find("reverb_on").getParentComponent()
                     ? effects
                     : sounds)
                    .insert(cap)
                    .second);
  for (const auto& [id, source] :
       {std::pair{"rate", "LFO"}, {"attack", "Envelope 1"}, {"attack_2", "Envelope 2"}})
    EXPECT_EQ(Find<audio::look::Dial>(id).cap, ColourOf(source)) << id;
}

// In its own colour, while the sound uses it.
TEST_F(EditorTest, AKnobLightsTheCardRoundIt) {
  auto& width = Find("width");
  const auto beside = editor->getLocalPoint(&width, juce::Point<int>(28, -3));
  const auto card = [&] { return Picture(*editor).getPixelAt(beside.x, beside.y); };
  const auto dark = card();
  Parameter("wave").setValueNotifyingHost(0.5f);  // Pulse.
  const auto lit = card();
  EXPECT_GT(lit.getGreen(), dark.getGreen() + 25);  // As its planet is.
  EXPECT_GT(lit.getGreen() - dark.getGreen(), lit.getBlue() - dark.getBlue());
}

TEST_F(EditorTest, ItsMarkIsThreeMoons) {
  const auto picture = Picture(Find("brand"), 2.0f);
  EXPECT_EQ(Pieces(picture.getClippedImage(audio::Brand::Mark() * 2)), 3);
}

TEST_F(EditorTest, CardsLineUpInColumns) {
  std::map<int, std::vector<int>> rows;  // Where each card starts, by its row's top.
  for (auto* child : editor->getChildren())
    if (dynamic_cast<audio::Section*>(child) != nullptr)
      rows[child->getY()].push_back(child->getX());
  ASSERT_EQ(rows.size(), 4u);
  const auto sounds = rows.begin()->second;
  const auto filter = std::next(rows.begin())->second;
  ASSERT_EQ(sounds.size(), 4u);
  EXPECT_EQ(filter, (std::vector{sounds[0], sounds[2], sounds[3]}));
  EXPECT_EQ(std::next(rows.begin(), 2)->second, (std::vector{sounds[0], sounds[1], sounds[3]}));
  EXPECT_EQ(rows.rbegin()->second, (std::vector{sounds[0], sounds[2]})) << "The effects";
}

TEST_F(EditorTest, EachSourceShowsOnAKnobWithAllTheRest) {
  Parameter("wave").setValueNotifyingHost(0.5f);  // Pulse.
  const std::vector<std::pair<juce::String, juce::Colour>> sources{
      {"lfo_", ColourOf("LFO")},
      {"envelope_", ColourOf("Envelope 1")},
      {"envelope_2_", ColourOf("Envelope 2")},
      {"velocity_", ColourOf("Velocity")},
      {"wheel_", ColourOf("Mod Wheel")}};
  for (const char* id : {"tune", "width", "level_1", "interval", "level_2", "noise_level", "cutoff",
                         "resonance", "level", "spread", "stereo"}) {
    for (const auto& source : sources) Parameter(source.first + id).setValueNotifyingHost(0.5f);
    Parameter(id).setValueNotifyingHost(0.5f);
    // Its middle, where it says how far it is turned.
    const auto middle = [&] {
      auto& column = *Find(id).getParentComponent();
      const auto centre = Find(id).getBounds().getCentre() * 2;
      return Picture(column, 2.0f).getClippedImage(juce::Rectangle(24, 24).withCentre(centre));
    };
    const auto bare = middle();
    for (const auto& source : sources) Parameter(source.first + id).setValueNotifyingHost(0.85f);
    const auto picture = Picture(*Find(id).getParentComponent(), 2.0f);  // All at once.
    for (const auto& [name, colour] : sources) EXPECT_GT(Pixels(picture, colour), 60) << name << id;
    EXPECT_TRUE(Same(middle(), bare)) << id;
  }
}

TEST_F(EditorTest, DroppingTheSecondEnvelopeOnAKnobRoutesIt) {
  DragSource("Envelope 2", Find("spread"));
  EXPECT_NEAR(Value("envelope_2_spread"), 0.5f, 1e-3f);
  EXPECT_EQ(Value("envelope_spread"), 0.0f);
}

// For looking at, and for README.md.
TEST_F(EditorTest, Pictures) {
  const char* const dir = std::getenv("TEST_UNDECLARED_OUTPUTS_DIR");
  if (dir == nullptr) GTEST_SKIP();
  const auto save = [&](const char* name) {
    juce::FileOutputStream out(juce::File(dir).getChildFile(name));
    EXPECT_TRUE(juce::PNGImageFormat().writeImageToStream(Picture(*editor, 2.0f), out));
  };
  save("initial.png");
  plugin->prepareToPlay(48000, 6000);
  juce::AudioBuffer<float> audio(2, 6000);
  juce::MidiBuffer midi;
  for (int note : {48, 55, 64, 71})
    midi.addEvent(juce::MidiMessage::noteOn(1, note, juce::uint8{100}), 0);
  plugin->processBlock(audio, midi);
  Parameter("wave_2").setValueNotifyingHost(0.5f);  // Pulse.
  Parameter("interval").setValueNotifyingHost(0.8f);
  Parameter("unison").setValueNotifyingHost(0.667f);      // Five.
  Parameter("filter_slope").setValueNotifyingHost(0.5f);  // 24 dB.
  Parameter("filter_drive").setValueNotifyingHost(0.3f);
  Parameter("cutoff").setValueNotifyingHost(0.45f);
  DragSource("LFO", Find("cutoff"));
  DragSource("LFO", Find("spread"));
  DragSource("LFO", Find("width"));
  DragSource("Envelope 1", Find("cutoff"));
  DragSource("Envelope 1", Find("level_2"));
  DragSource("Envelope 2", Find("spread"));
  DragSource("Velocity", Find("cutoff"));
  DragSource("Mod Wheel", Find("resonance"));
  DragSource("Mod Wheel", Find("noise_level"));
  Parameter("stereo").setValueNotifyingHost(0.4f);
  Parameter("noise_level").setValueNotifyingHost(0.25f);
  auto& sync = dynamic_cast<juce::AudioParameterChoice&>(Parameter("sync"));
  sync = sync.choices.indexOf("1/8 dotted");
  save("chord.png");
}

}  // namespace
}  // namespace polymoon
