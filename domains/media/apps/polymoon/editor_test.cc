#include "domains/media/libs/audio/testing/editor_test.h"

#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <cstdlib>
#include <iterator>
#include <map>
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
            "Drag LFO, Envelope 1 or Envelope 2 onto a knob to move it");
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

TEST_F(EditorTest, EveryChoiceIsADropdown) {
  EXPECT_EQ(Dropdowns(), (std::vector<juce::String>{"wave", "wave_2", "unison", "filter_type",
                                                    "filter_slope", "shape", "sync"}));
}

// By colour: a source's own, and one apiece for the rest.
TEST_F(EditorTest, EachCardsKnobsAreAPlanetOfItsOwn) {
  std::map<juce::uint32, juce::Component*> cards;
  for (auto* component : Descendants()) {
    auto* const dial = dynamic_cast<audio::look::Dial*>(component);
    if (dial == nullptr) continue;
    auto* const card = dial->findParentComponentOfClass<audio::Section>();
    EXPECT_TRUE(dial->cap.isOpaque()) << dial->getComponentID();
    EXPECT_EQ(cards.try_emplace(dial->cap.getARGB(), card).first->second, card)
        << dial->getComponentID();
  }
  EXPECT_EQ(cards.size(), 8u);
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

TEST_F(EditorTest, ItsMarkHasSeveralMoons) {
  auto& brand = Find<audio::Brand>("brand");
  const auto mark = Picture(brand).getClippedImage(audio::Brand::Mark());
  audio::Brand plain(plugin->getName(), audio::Phases({audio::kCrescent}));
  plain.setLookAndFeel(&editor->getLookAndFeel());
  EXPECT_FALSE(Same(mark, Picture(plain).getClippedImage(audio::Brand::Mark())));
  plain.setLookAndFeel(nullptr);
}

TEST_F(EditorTest, CardsLineUpInColumns) {
  std::map<int, std::vector<int>> rows;  // Where each card starts, by its row's top.
  for (auto* child : editor->getChildren())
    if (dynamic_cast<audio::Section*>(child) != nullptr)
      rows[child->getY()].push_back(child->getX());
  ASSERT_EQ(rows.size(), 3u);
  const auto oscillators = rows.begin()->second;
  const auto filter = std::next(rows.begin())->second;
  EXPECT_EQ(rows.rbegin()->second, oscillators);
  EXPECT_EQ(filter, (std::vector{oscillators.front(), oscillators.back()}));
}

TEST_F(EditorTest, EachOfThreeSourcesShowsOnAKnob) {
  Parameter("wave").setValueNotifyingHost(0.5f);  // Pulse.
  const std::vector<std::pair<juce::String, juce::Colour>> sources{
      {"lfo_", ColourOf("LFO")},
      {"envelope_", ColourOf("Envelope 1")},
      {"envelope_2_", ColourOf("Envelope 2")}};
  for (const char* id : {"tune", "width", "level_1", "interval", "level_2", "cutoff", "resonance",
                         "level", "spread", "stereo"}) {
    for (const auto& source : sources) Parameter(source.first + id).setValueNotifyingHost(0.5f);
    Parameter(id).setValueNotifyingHost(0.5f);
    for (const auto& source : sources) Parameter(source.first + id).setValueNotifyingHost(0.85f);
    const auto picture = Picture(*Find(id).getParentComponent(), 2.0f);  // All at once.
    for (const auto& [name, colour] : sources) EXPECT_GT(Pixels(picture, colour), 60) << name << id;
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
  Parameter("stereo").setValueNotifyingHost(0.4f);
  auto& sync = dynamic_cast<juce::AudioParameterChoice&>(Parameter("sync"));
  sync = sync.choices.indexOf("1/8 dotted");
  save("chord.png");
}

}  // namespace
}  // namespace polymoon
