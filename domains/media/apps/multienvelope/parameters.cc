#include "domains/media/apps/multienvelope/parameters.h"

#include "domains/media/libs/audio/dsp/song.h"
#include "domains/media/libs/audio/plugin/parameters.h"

namespace multienvelope {
namespace {

// -1..1, always with a sign.
constinit const audio::Unit kBend = {
    [](float bend, int) {
      const int whole = juce::roundToInt(bend * 100.0f);
      return (whole > 0 ? "+" : "") + juce::String(whole);
    },
    [](const juce::String& text) { return text.getFloatValue() / 100.0f; }};

constinit const audio::Unit kController = {
    [](float number, int) {
      const int whole = juce::roundToInt(number);
      return whole == 0 ? juce::String("Off") : "CC " + juce::String(whole);
    },
    [](const juce::String& text) { return text.retainCharacters("0123456789.").getFloatValue(); }};

juce::StringArray Names(const auto& names) {
  juce::StringArray all;
  for (const char* name : names) all.add(name);
  return all;
}

int Whole(const std::atomic<float>* value) { return juce::roundToInt(value->load()); }

}  // namespace

juce::String NameOf(size_t output) {
  return output < kEnvelopes ? "Envelope " + juce::String(output + 1)
                             : "LFO " + juce::String(output - kEnvelopes + 1);
}

juce::AudioProcessorValueTreeState::ParameterLayout CreateParameters() {
  const Patch initial;
  const juce::NormalisableRange<float> controllers(0.0f, static_cast<float>(kMostCc));
  juce::AudioProcessorValueTreeState::ParameterLayout layout;
  for (size_t i = 0; i < kEnvelopes; ++i) {
    const auto& ids = id::kEnvelope[i];
    const auto& envelope = initial.envelopes[i];
    const auto named = [&](const char* what) { return NameOf(i) + " " + what; };
    layout.add(
        audio::Choice(ids.shape, named("Shape"), {"ADSR", "Custom"}, envelope.custom ? 1 : 0),
        audio::FloatOn(ids.attack, named("Attack"), audio::Ratios(0.0005f, 10.0f),
                       envelope.adsr.attack_s, audio::kQuickSeconds),
        audio::FloatOn(ids.decay, named("Decay"), audio::Ratios(0.001f, 10.0f),
                       envelope.adsr.decay_s, audio::kSeconds),
        audio::Float(ids.sustain, named("Sustain"), {0.0f, 1.0f, 0.5f}, envelope.adsr.sustain,
                     audio::kPercent),
        audio::FloatOn(ids.release, named("Release"), audio::Ratios(0.001f, 10.0f),
                       envelope.adsr.release_s, audio::kSeconds),
        audio::Float(ids.attack_bend, named("Attack Bend"), {-1.0f, 1.0f, 0.0f},
                     envelope.adsr.attack_bend, kBend),
        audio::Float(ids.decay_bend, named("Decay Bend"), {-1.0f, 1.0f, 0.0f},
                     envelope.adsr.decay_bend, kBend),
        audio::Float(ids.release_bend, named("Release Bend"), {-1.0f, 1.0f, 0.0f},
                     envelope.adsr.release_bend, kBend),
        audio::FloatOn(ids.length, named("Length"), audio::Ratios(0.01f, 30.0f), envelope.length_s,
                       audio::kSeconds),
        audio::Choice(ids.notes, named("Starts"), {"Every Note", "First Note"},
                      envelope.every_note ? 0 : 1),
        audio::Float(ids.amount, named("Amount"), {0.0f, 1.0f, 0.5f}, envelope.amount,
                     audio::kPercent),
        audio::Choice(ids.way, named("Way"), {"Up", "Down"}, envelope.upside_down ? 1 : 0),
        audio::FloatOn(ids.cc, named("CC"), controllers, 0.0f, kController));
  }
  for (size_t i = 0; i < kLfos; ++i) {
    const auto& ids = id::kLfo[i];
    const auto& lfo = initial.lfos[i];
    const auto named = [&](const char* what) { return NameOf(kEnvelopes + i) + " " + what; };
    layout.add(
        audio::Choice(ids.shape, named("Shape"), Names(kWaves), static_cast<int>(lfo.wave)),
        audio::Sync(ids.sync, named("Sync"), lfo.sync, 1),
        audio::FloatOn(ids.rate, named("Rate"), audio::Ratios(0.01f, 50.0f), lfo.hz,
                       audio::kSlowHertz),
        audio::Choice(ids.run, named("Run"), Names(audio::kLfoRuns), static_cast<int>(lfo.run)),
        audio::Choice(ids.polarity, named("Polarity"), {"Bipolar", "Unipolar"},
                      lfo.one_way ? 1 : 0),
        audio::Float(ids.amount, named("Amount"), {0.0f, 1.0f, 0.5f}, lfo.amount, audio::kPercent),
        audio::FloatOn(ids.cc, named("CC"), controllers, 0.0f, kController));
  }
  return layout;
}

const std::vector<audio::FactorySound>& FactorySounds() {
  const auto& env = id::kEnvelope;
  const auto& lfo = id::kLfo;
  static const std::vector<audio::FactorySound> kSounds{
      {"Init", {}},
      {"Pluck and Wobble",
       {{env[0].attack, 0.001f},
        {env[0].decay, 0.25f},
        {env[0].sustain, 0.0f},
        {env[0].release, 0.25f},
        {lfo[0].rate, 5.5f},
        {lfo[0].amount, 0.3f}}},
      {"Slow Swell",
       {{env[0].attack, 2.0f},
        {env[0].attack_bend, 0.5f},
        {env[0].sustain, 1.0f},
        {env[0].release, 3.0f},
        {env[0].notes, 1.0f},
        {lfo[0].rate, 0.1f},
        {lfo[0].polarity, 1.0f}}},
      {"Pump",
       {{lfo[0].shape, static_cast<float>(Wave::kSawUp)},
        {lfo[0].sync, 8.0f},
        {lfo[0].polarity, 1.0f},
        {lfo[1].shape, static_cast<float>(Wave::kSquare)},
        {lfo[1].sync, 11.0f},
        {lfo[1].polarity, 1.0f}}},
      {"Steps",
       {{lfo[0].shape, static_cast<float>(Wave::kRandom)},
        {lfo[0].sync, 14.0f},
        {lfo[1].shape, static_cast<float>(Wave::kCoin)},
        {lfo[1].sync, 8.0f},
        {env[0].attack, 0.001f},
        {env[0].decay, 0.08f},
        {env[0].sustain, 0.0f}}},
      {"Weather",
       {{lfo[0].shape, static_cast<float>(Wave::kPerlin)},
        {lfo[0].rate, 0.3f},
        {lfo[1].shape, static_cast<float>(Wave::kWalk)},
        {lfo[1].rate, 0.5f},
        {lfo[2].shape, static_cast<float>(Wave::kChaos)},
        {lfo[2].rate, 0.8f},
        {lfo[3].shape, static_cast<float>(Wave::kSmooth)},
        {lfo[3].rate, 0.15f}}},
  };
  return kSounds;
}

PatchReader::PatchReader(const juce::AudioProcessorValueTreeState& state) {
  const auto value = [&](const char* id) { return state.getRawParameterValue(id); };
  for (size_t i = 0; i < kEnvelopes; ++i) {
    const auto& ids = id::kEnvelope[i];
    envelopes_[i] = {.shape = value(ids.shape),
                     .attack = value(ids.attack),
                     .decay = value(ids.decay),
                     .sustain = value(ids.sustain),
                     .release = value(ids.release),
                     .attack_bend = value(ids.attack_bend),
                     .decay_bend = value(ids.decay_bend),
                     .release_bend = value(ids.release_bend),
                     .length = value(ids.length),
                     .notes = value(ids.notes),
                     .amount = value(ids.amount),
                     .way = value(ids.way),
                     .cc = value(ids.cc)};
  }
  for (size_t i = 0; i < kLfos; ++i) {
    const auto& ids = id::kLfo[i];
    lfos_[i] = {.shape = value(ids.shape),
                .sync = value(ids.sync),
                .rate = value(ids.rate),
                .run = value(ids.run),
                .polarity = value(ids.polarity),
                .amount = value(ids.amount),
                .cc = value(ids.cc)};
  }
}

Patch PatchReader::Read() const {
  Patch patch;
  for (size_t i = 0; i < kEnvelopes; ++i) {
    const auto& at = envelopes_[i];
    patch.envelopes[i] = {.custom = Whole(at.shape) != 0,
                          .adsr = {.attack_s = at.attack->load(),
                                   .decay_s = at.decay->load(),
                                   .sustain = at.sustain->load(),
                                   .release_s = at.release->load(),
                                   .attack_bend = at.attack_bend->load(),
                                   .decay_bend = at.decay_bend->load(),
                                   .release_bend = at.release_bend->load()},
                          .length_s = at.length->load(),
                          .every_note = Whole(at.notes) == 0,
                          .amount = at.amount->load(),
                          .upside_down = Whole(at.way) != 0};
  }
  for (size_t i = 0; i < kLfos; ++i) {
    const auto& at = lfos_[i];
    patch.lfos[i] = {.wave = static_cast<Wave>(Whole(at.shape)),
                     .hz = at.rate->load(),
                     .sync = Whole(at.sync),
                     .run = static_cast<audio::LfoRun>(Whole(at.run)),
                     .one_way = Whole(at.polarity) != 0,
                     .amount = at.amount->load()};
  }
  return patch;
}

std::array<int, kOutputs> PatchReader::Controllers() const {
  std::array<int, kOutputs> controllers;
  for (size_t i = 0; i < kEnvelopes; ++i) controllers[i] = Whole(envelopes_[i].cc);
  for (size_t i = 0; i < kLfos; ++i) controllers[kEnvelopes + i] = Whole(lfos_[i].cc);
  return controllers;
}

}  // namespace multienvelope
