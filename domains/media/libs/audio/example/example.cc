#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <utility>
#include <vector>

#include "domains/media/libs/audio/dsp/envelope.h"
#include "domains/media/libs/audio/dsp/note_stack.h"
#include "domains/media/libs/audio/dsp/oscillator.h"
#include "domains/media/libs/audio/dsp/smoothing.h"
#include "domains/media/libs/audio/plugin/chances.h"
#include "domains/media/libs/audio/plugin/depths.h"
#include "domains/media/libs/audio/plugin/instrument.h"
#include "domains/media/libs/audio/plugin/parameters.h"
#include "domains/media/libs/audio/routing/routing.h"
#include "domains/media/libs/audio/ui/editor.h"

// The smallest whole synth: a wave, a pitch its envelope can bend, and a level.
namespace example {
namespace {

using audio::Wave;

struct Depths {
  float pitch = 0.0f;
};
struct Patch {
  Wave wave = Wave::kSaw;
  float pitch = 0.0f;
  float decay_s = 0.2f;
  float level = 0.5f;
  Depths strike{.pitch = 12.0f};
};

constexpr std::array kSources{audio::Source<Patch, Depths>{"Strike", &Patch::strike, 0}};
constexpr std::array<audio::Route<Depths, 1>, 1> kRoutes{
    {{"pitch", "Pitch", &Depths::pitch, 48.0f, {"strike_pitch"}, {12.0f}}}};

const std::vector<audio::FactorySound> kSounds{
    {"Plain", {}}, {"Low", {{"pitch", -12.0f}, {"strike_pitch", 0.0f}}}};

audio::Chances NewSounds() {
  return {.spans = {{"decay", 0.05f, 1.0f}},
          .picks = {{"wave", audio::Chances::InOrder({1, 1, 1})}},
          .ways = audio::WaysOf<kSources, kRoutes>({}),
          .kept = {"pitch", "level"}};
}

juce::AudioProcessorValueTreeState::ParameterLayout Parameters() {
  juce::AudioProcessorValueTreeState::ParameterLayout layout;
  layout.add(audio::Choice("wave", "Wave", {"Saw", "Triangle", "Sine"}, 0),
             audio::Float("pitch", "Pitch", {-24.0f, 24.0f, 0.0f}, 0.0f, audio::kSemitones),
             audio::Float("decay", "Decay", {0.01f, 2.0f, 0.2f}, 0.2f, audio::kSeconds),
             audio::Float("level", "Level", {0.0f, 1.0f, 0.5f}, 0.5f, audio::kPercent));
  audio::AddDepths<kSources, kRoutes>(
      layout, Patch{}, [](const auto&) -> const audio::Unit& { return audio::kSemitones; });
  return layout;
}

// A plain backdrop, where a real plug-in would have a photograph.
struct Art {
  audio::look::Backdrop backdrop{
      audio::look::kDay, [] {
        juce::Image sky(juce::Image::RGB, 90, 160, true);
        juce::Graphics g(sky);
        g.setGradientFill(juce::ColourGradient::vertical(
            juce::Colours::lavender, juce::Colours::lightblue, sky.getBounds()));
        g.fillAll();
        return sky;
      }};
};
struct HoldsArt {
  const juce::SharedResourcePointer<Art> art_;
};

class Window final : public juce::Component {
  void paint(juce::Graphics& g) override {
    audio::look::Place(g, art_->backdrop.Glass(), getLocalBounds());
  }
  const juce::SharedResourcePointer<Art> art_;
};

class Editor final : private HoldsArt, public audio::Editor {
 public:
  Editor(juce::AudioProcessorValueTreeState& state, audio::Presets& presets)
      : audio::Editor({
            .state = state,
            .presets = presets,
            .backdrop = art_->backdrop,
            .window_height = 8 * audio::look::kGrid,
            .sources = {{"Strike", juce::Colours::darkgreen, juce::Colours::darkgreen,
                         audio::SourceView::Mark::kPeak, false}},
            .routes = audio::ViewsOf<kRoutes>([](const auto&) { return false; }),
        }) {
    auto tone = Knobs({"pitch"});
    tone.push_back(Pick("wave", audio::Picker::kWide,
                        {audio::Cycles(Wave::kSaw, 0.5f), audio::Cycles(Wave::kTriangle, 0.5f),
                         audio::Cycles(Wave::kSine, 0.5f)}));
    AddRow(Titled("Tone", std::move(tone)), Moving(0, Knobs({"decay"})),
           Titled("Output", Knobs({"level"})));
    Finish(window_);
  }

 private:
  Window window_;
};

class Processor final : public audio::Instrument {
 public:
  Processor() : Instrument("Example", Parameters(), kSounds, NewSounds()) {}

  double getTailLengthSeconds() const override { return *decay_; }
  juce::AudioProcessorEditor* createEditor() override { return new Editor(state(), presets()); }

 private:
  void Prepare(float sample_rate) override {
    sample_rate_ = sample_rate;
    smoothing_ = audio::Approach(0.02f, 0.01f, sample_rate);
    Silence();
  }
  void Silence() override {
    held_.Clear();
    envelope_.Reset();
  }
  void StartBlock() override {
    patch_.wave = std::array{Wave::kSaw, Wave::kTriangle, Wave::kSine}[static_cast<size_t>(*wave_)];
    patch_.pitch = *pitch_;
    patch_.decay_s = *decay_;
    patch_.level = *level_;
    depths_.Read(patch_);
  }
  void Render(float* out, int samples) override {
    for (int i = 0; i < samples; ++i) out[i] = Next();
  }
  void NoteOn(int note, float velocity) override {
    if (envelope_.idle()) {
      oscillator_.Reset();
      modulation_.Snap(patch_);
      gain_.Snap(patch_.level * velocity);
    }
    held_.Press(note);
    note_ = note;
    velocity_ = velocity;
    envelope_.Gate(true);
  }
  void NoteOff(int note) override {
    if (!held_.Release(note)) return;
    held_.empty() ? envelope_.Gate(false) : static_cast<void>(note_ = held_.top());
  }
  void ReleaseAll() override {
    held_.Clear();
    envelope_.Gate(false);
  }
  void Bend(float semitones) override { bend_ = semitones; }

  float Next() {
    if (envelope_.idle()) return 0.0f;
    const float strike =
        envelope_.Next({0.002f, patch_.decay_s, 0.5f, patch_.decay_s}, sample_rate_);
    modulation_.Follow(patch_, smoothing_);
    const float pitch =
        static_cast<float>(note_) + bend_ + patch_.pitch + modulation_.Of(&Depths::pitch, {strike});
    const float hz = 440.0f * std::exp2((pitch - 69.0f) / 12.0f);
    return std::tanh(oscillator_.Next(patch_.wave, std::min(hz / sample_rate_, 0.5f), 0.5f)) *
           strike * gain_.Next(patch_.level * velocity_, smoothing_);
  }

  using Value = const std::atomic<float>*;
  const Value wave_ = state().getRawParameterValue("wave");
  const Value pitch_ = state().getRawParameterValue("pitch");
  const Value decay_ = state().getRawParameterValue("decay");
  const Value level_ = state().getRawParameterValue("level");
  const audio::DepthReader<kSources, kRoutes> depths_{state()};
  Patch patch_;
  float sample_rate_ = 48000.0f;
  float smoothing_ = 0.0f;
  audio::NoteStack held_;
  audio::Oscillator oscillator_;
  audio::Envelope envelope_;
  audio::Modulation<kSources, kRoutes> modulation_;
  audio::Smoothed gain_;
  int note_ = 60;
  float velocity_ = 0.0f;
  float bend_ = 0.0f;
};

}  // namespace
}  // namespace example

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new example::Processor; }
