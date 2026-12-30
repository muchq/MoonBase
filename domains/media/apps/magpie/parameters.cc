#include "domains/media/apps/magpie/parameters.h"

#include "domains/media/libs/audio/dsp/delay.h"
#include "domains/media/libs/audio/dsp/reverb.h"
#include "domains/media/libs/audio/plugin/parameters.h"

namespace magpie {
namespace {

constinit const audio::Unit kMetres = {
    [](float metres, int) { return juce::String(metres, metres < 9.95f ? 1 : 0) + " m"; },
    [](const juce::String& text) { return text.getFloatValue(); }};

const audio::Unit& DepthUnit(const Route& route) {
  if (route.depth == &Depths::tune_semitones) return audio::kSemitones;
  if (route.depth == &Depths::cutoff_octaves) return audio::kOctaves;
  if (route.depth == &Depths::level_db) return audio::kGain;
  return audio::kShare;
}

}  // namespace

juce::AudioProcessorValueTreeState::ParameterLayout CreateParameters() {
  using audio::Float;
  const Patch initial;
  const auto percent = [](const char* id, const char* name, float value) {
    return Float(id, name, {0.0f, 1.0f, 0.5f}, value, audio::kPercent);
  };
  juce::AudioProcessorValueTreeState::ParameterLayout layout{
      Float(id::kTune, "Tune", {-48.0f, 48.0f, 0.0f}, initial.tune_semitones, audio::kSemitones),
      percent(id::kStart, "Start", initial.start),
      percent(id::kEnd, "End", initial.end),
      audio::Choice(id::kLoop, "Loop", {"Off", "On"}, initial.loop),
      percent(id::kLoopStart, "Loop Start", initial.loop_start),
      // In the order of the enum.
      audio::Choice(id::kFilterType, "Filter Type", {"Low-pass", "High-pass", "Band-pass", "Notch"},
                    static_cast<int>(initial.filter_type)),
      audio::FloatOn(id::kCutoff, "Cutoff", audio::Ratios(20.0f, 20000.0f), initial.cutoff_hz,
                     audio::kHertz),
      percent(id::kResonance, "Resonance", initial.resonance),
      Float(id::kDrive, "Drive", {0.0f, 24.0f, 12.0f}, initial.drive_db, audio::kDecibels),
      Float(id::kAttack, "Envelope Attack", {0.001f, 5.0f, 0.2f}, initial.envelope.attack_s,
            audio::kSeconds),
      Float(id::kDecay, "Envelope Decay", {0.005f, 5.0f, 0.4f}, initial.envelope.decay_s,
            audio::kSeconds),
      percent(id::kSustain, "Envelope Sustain", initial.envelope.sustain),
      Float(id::kRelease, "Envelope Release", {0.005f, 5.0f, 0.4f}, initial.envelope.release_s,
            audio::kSeconds),
      Float(id::kLevel, "Level", {audio::kSilentDb, 0.0f, -12.0f},
            juce::Decibels::gainToDecibels(initial.level), audio::kDecibels),
      percent(id::kVelocity, "Velocity", initial.velocity),
      percent(id::kEcho, "Echo Level", initial.effects.echo),
      audio::Sync(id::kEchoSync, "Echo Sync", 0, 1),
      Float(id::kEchoTime, "Echo Time", {0.01f, 2.0f, 0.3f}, initial.effects.echo_time_s,
            audio::kSeconds),
      // Less than all of it, so that every echo ends.
      Float(id::kEchoFeedback, "Echo Feedback", {0.0f, 0.9f, 0.45f}, initial.effects.echo_feedback,
            audio::kPercent),
      percent(id::kReverb, "Reverb Level", initial.effects.reverb),
      audio::FloatOn(id::kReverbSize, "Reverb Size",
                     audio::Ratios(audio::Reverb::kSmallest, audio::Reverb::kLargest),
                     initial.effects.reverb_size_m, kMetres),
      audio::FloatOn(id::kReverbDecay, "Reverb Decay",
                     audio::Ratios(audio::Reverb::kShortest, 10.0f), initial.effects.reverb_decay_s,
                     audio::kSeconds),
  };
  audio::AddDepths<kSources, kRoutes>(layout, initial, DepthUnit);
  return layout;
}

PatchReader::PatchReader(const juce::AudioProcessorValueTreeState& state)
    : loop_(state.getRawParameterValue(id::kLoop)),
      filter_type_(state.getRawParameterValue(id::kFilterType)),
      level_(state.getRawParameterValue(id::kLevel)),
      echo_sync_(state.getRawParameterValue(id::kEchoSync)),
      controls_{{{state.getRawParameterValue(id::kTune), &Patch::tune_semitones},
                 {state.getRawParameterValue(id::kStart), &Patch::start},
                 {state.getRawParameterValue(id::kEnd), &Patch::end},
                 {state.getRawParameterValue(id::kLoopStart), &Patch::loop_start},
                 {state.getRawParameterValue(id::kCutoff), &Patch::cutoff_hz},
                 {state.getRawParameterValue(id::kResonance), &Patch::resonance},
                 {state.getRawParameterValue(id::kDrive), &Patch::drive_db},
                 {state.getRawParameterValue(id::kVelocity), &Patch::velocity}}},
      envelope_{
          {{state.getRawParameterValue(id::kAttack), &audio::Envelope::Settings::attack_s},
           {state.getRawParameterValue(id::kDecay), &audio::Envelope::Settings::decay_s},
           {state.getRawParameterValue(id::kSustain), &audio::Envelope::Settings::sustain},
           {state.getRawParameterValue(id::kRelease), &audio::Envelope::Settings::release_s}}},
      effects_{{{state.getRawParameterValue(id::kEcho), &EffectSettings::echo},
                {state.getRawParameterValue(id::kEchoTime), &EffectSettings::echo_time_s},
                {state.getRawParameterValue(id::kEchoFeedback), &EffectSettings::echo_feedback},
                {state.getRawParameterValue(id::kReverb), &EffectSettings::reverb},
                {state.getRawParameterValue(id::kReverbSize), &EffectSettings::reverb_size_m},
                {state.getRawParameterValue(id::kReverbDecay), &EffectSettings::reverb_decay_s}}},
      depths_(state) {}

size_t PatchReader::EchoNote() const {
  return static_cast<size_t>(juce::roundToInt(echo_sync_->load()));
}

Patch PatchReader::Read(const audio::Song& song) const {
  Patch patch;
  patch.loop = juce::roundToInt(loop_->load()) == 1;
  patch.filter_type = static_cast<FilterType>(juce::roundToInt(filter_type_->load()));
  patch.level = juce::Decibels::decibelsToGain(level_->load(), audio::kSilentDb);
  for (const auto& [value, control] : controls_) patch.*control = value->load();
  for (const auto& [value, stage] : envelope_) patch.envelope.*stage = value->load();
  for (const auto& [value, control] : effects_) patch.effects.*control = value->load();
  if (const size_t note = EchoNote(); note != 0)
    patch.effects.echo_time_s = audio::Delay::SecondsOf(audio::kNoteLengths[note], song);
  depths_.Read(patch);
  return patch;
}

Patch PatchReader::Slowest() const {
  Patch patch = Read({});
  if (EchoNote() != 0) patch.effects.echo_time_s = audio::Delay::kLongest;
  return patch;
}

}  // namespace magpie
