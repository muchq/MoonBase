#include "domains/media/apps/trucks/parameters.h"

#include <cmath>

#include "domains/media/apps/trucks/synth.h"
#include "domains/media/libs/audio/dsp/lfo.h"
#include "domains/media/libs/audio/plugin/parameters.h"

namespace trucks {
namespace {

constexpr audio::Range kShareRange{0.0f, 1.0f, 0.5f};

constinit const audio::Unit kGrains = {
    [](float value, int length) {
      return value > 0.99f * kSolid ? juce::String("Solid") : audio::kHertz.format(value, length);
    },
    [](const juce::String& text) {
      return text.containsIgnoreCase("solid") ? kSolid : audio::kHertz.parse(text);
    }};
constinit const audio::Unit kCount = {
    [](float value, int) { return juce::String(juce::roundToInt(value)); },
    [](const juce::String& text) { return text.getFloatValue(); }};

const audio::Unit& DepthUnit(const Route& route) {
  const auto is = [&](auto... depths) { return ((route.depth == depths) || ...); };
  if (is(&Depths::grain_octaves, &Depths::noise_cutoff_octaves, &Depths::metal_cutoff_octaves,
         &Depths::boom_octaves, &Depths::shell_octaves, &Depths::ring_octaves,
         &Depths::noise_decay_octaves, &Depths::metal_decay_octaves, &Depths::boom_decay_octaves))
    return audio::kOctaves;
  if (is(&Depths::metal_semitones, &Depths::drop_semitones, &Depths::tune_semitones))
    return audio::kSemitones;
  if (is(&Depths::drive_db, &Depths::level_db)) return audio::kGain;
  return audio::kShare;
}

template <size_t kCount>
juce::StringArray Names(const std::array<const char*, kCount>& names) {
  return {names.data(), static_cast<int>(kCount)};
}

using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;

void AddContour(Layout& layout, const id::Contour& ids, const juce::String& of,
                const Contour& initial) {
  layout.add(
      audio::Float(ids.attack, of + " Attack", {0.0f, 2.0f, 0.1f}, initial.attack_s,
                   audio::kSeconds),
      audio::Float(ids.hold, of + " Hold", {0.0f, 2.0f, 0.1f}, initial.hold_s, audio::kSeconds),
      audio::Float(ids.decay, of + " Decay", {0.002f, 10.0f, 0.4f}, initial.decay_s,
                   audio::kSeconds),
      audio::Float(ids.curve, of + " Curve", {-1.0f, 1.0f, 0.0f}, initial.curve, audio::kShare),
      audio::FloatOn(ids.hits, of + " Hits", {1.0f, static_cast<float>(kMostHits), 1.0f},
                     initial.hits, kCount),
      audio::Float(ids.gap, of + " Gap", {0.002f, 1.0f, 0.05f}, initial.gap_s, audio::kSeconds),
      audio::Float(ids.bounce, of + " Bounce", kShareRange, initial.bounce, audio::kPercent));
}

void AddFilter(Layout& layout, const id::Filter& ids, const juce::String& of,
               const audio::FilterSettings& initial) {
  layout.add(audio::Choice(ids.type, of + " Type", {"Low-pass", "High-pass", "Band-pass", "Notch"},
                           static_cast<int>(initial.type)),
             audio::Choice(ids.slope, of + " Slope", {"12 dB/oct", "24 dB/oct", "48 dB/oct"},
                           static_cast<int>(initial.slope)),
             audio::FloatOn(ids.cutoff, of + " Cutoff", audio::Ratios(20.0f, 20000.0f),
                            initial.cutoff_hz, audio::kHertz),
             audio::Float(ids.resonance, of + " Resonance", kShareRange, initial.resonance,
                          audio::kPercent));
}

}  // namespace

Layout CreateParameters() {
  const Patch initial;
  Layout layout;
  const auto level = [&](Layer layer, const juce::String& of) {
    layout.add(audio::Float(id::kLevels[layer], of + " Level", kShareRange, initial.levels[layer],
                            audio::kPercent));
    AddContour(layout, id::kContour[layer], of, initial.contours[layer]);
  };
  layout.add(audio::FloatOn(id::kGrain, "Noise Grain", audio::Ratios(3.0f, kSolid),
                            initial.grain_hz, kGrains),
             audio::Float(id::kColour, "Noise Colour", {-1.0f, 1.0f, 0.0f}, initial.colour,
                          audio::kShare));
  AddFilter(layout, id::kFilter[kNoise], "Noise", initial.filters[kNoise]);
  level(kNoise, "Noise");
  layout.add(
      audio::Choice(id::kMetal, "Metal Kind", Names(kMetals), static_cast<int>(initial.metal)),
      audio::Float(id::kMetalPitch, "Metal Pitch", {-24.0f, 24.0f, 0.0f}, initial.metal_semitones,
                   audio::kSemitones));
  AddFilter(layout, id::kFilter[kMetal], "Metal", initial.filters[kMetal]);
  level(kMetal, "Metal");
  layout.add(audio::FloatOn(id::kBoomPitch, "Boom Pitch", audio::Ratios(20.0f, 5000.0f),
                            initial.boom_hz, audio::kHertz),
             audio::Float(id::kDrop, "Boom Drop", {0.0f, 60.0f, 24.0f}, initial.drop_semitones,
                          audio::kSemitones),
             audio::Float(id::kDropTime, "Boom Drop Time", {0.002f, 2.0f, 0.08f}, initial.drop_s,
                          audio::kSeconds));
  level(kBoom, "Boom");
  layout.add(
      audio::Choice(id::kMaterial, "Shell Material", Names(kMaterials),
                    static_cast<int>(initial.material)),
      audio::FloatOn(id::kShellPitch, "Shell Pitch", audio::Ratios(30.0f, 4000.0f),
                     initial.shell_hz, audio::kHertz),
      audio::FloatOn(id::kRing, "Shell Ring", audio::Ratios(0.02f, 10.0f), initial.ring_s,
                     audio::kSeconds),
      audio::Float(id::kShellMix, "Shell Mix", kShareRange, initial.shell_mix, audio::kPercent),
      audio::Float(id::kDrive, "Drive", {0.0f, kDeepestDrive, 12.0f}, initial.drive_db,
                   audio::kGain),
      audio::Float(id::kWidth, "Width", kShareRange, initial.width, audio::kPercent),
      audio::Float(id::kLevel, "Level", {audio::kSilentDb, 0.0f, -12.0f},
                   juce::Decibels::gainToDecibels(initial.level), audio::kDecibels),
      audio::Float(id::kTune, "Tune", {-24.0f, 24.0f, 0.0f}, initial.tune_semitones,
                   audio::kSemitones),
      audio::Float(id::kKeyTrack, "Key Track", kShareRange, initial.key_track, audio::kPercent),
      audio::Choice(id::kChoke, "Choke", {"Off", "On"}, initial.choke ? 1 : 0));
  AddContour(layout, id::kSpare, "Envelope", initial.spare);
  layout.add(
      audio::Choice(id::kShape, "LFO Shape", Names(audio::kLfoShapes),
                    static_cast<int>(initial.swing.shape)),
      audio::Sync(id::kSync, "LFO Sync", initial.swing.sync, 1),
      audio::FloatOn(id::kRate, "LFO Rate", audio::Ratios(0.05f, 50.0f), initial.swing.hz,
                     audio::kSlowHertz),
      audio::Choice(id::kRun, "LFO Run", Names(audio::kLfoRuns),
                    static_cast<int>(initial.swing.run)),
      audio::Float(id::kVelocity, "Velocity", kShareRange, initial.velocity, audio::kPercent));
  audio::AddDepths<kSources, kRoutes>(layout, initial, DepthUnit);
  return layout;
}

PatchReader::PatchReader(const juce::AudioProcessorValueTreeState& state)
    : controls_{{state.getRawParameterValue(id::kGrain), &Patch::grain_hz},
                {state.getRawParameterValue(id::kColour), &Patch::colour},
                {state.getRawParameterValue(id::kMetalPitch), &Patch::metal_semitones},
                {state.getRawParameterValue(id::kBoomPitch), &Patch::boom_hz},
                {state.getRawParameterValue(id::kDrop), &Patch::drop_semitones},
                {state.getRawParameterValue(id::kDropTime), &Patch::drop_s},
                {state.getRawParameterValue(id::kShellPitch), &Patch::shell_hz},
                {state.getRawParameterValue(id::kRing), &Patch::ring_s},
                {state.getRawParameterValue(id::kShellMix), &Patch::shell_mix},
                {state.getRawParameterValue(id::kDrive), &Patch::drive_db},
                {state.getRawParameterValue(id::kWidth), &Patch::width},
                {state.getRawParameterValue(id::kTune), &Patch::tune_semitones},
                {state.getRawParameterValue(id::kKeyTrack), &Patch::key_track},
                {state.getRawParameterValue(id::kVelocity), &Patch::velocity}},
      swing_{state.getRawParameterValue(id::kShape), state.getRawParameterValue(id::kSync),
             state.getRawParameterValue(id::kRate), state.getRawParameterValue(id::kRun)},
      metal_(state.getRawParameterValue(id::kMetal)),
      material_(state.getRawParameterValue(id::kMaterial)),
      choke_(state.getRawParameterValue(id::kChoke)),
      level_(state.getRawParameterValue(id::kLevel)),
      depths_(state) {
  const auto stages = [&](const id::Contour& ids) {
    return Stages{{state.getRawParameterValue(ids.attack), &Contour::attack_s},
                  {state.getRawParameterValue(ids.hold), &Contour::hold_s},
                  {state.getRawParameterValue(ids.decay), &Contour::decay_s},
                  {state.getRawParameterValue(ids.curve), &Contour::curve},
                  {state.getRawParameterValue(ids.hits), &Contour::hits},
                  {state.getRawParameterValue(ids.gap), &Contour::gap_s},
                  {state.getRawParameterValue(ids.bounce), &Contour::bounce}};
  };
  for (size_t i = 0; i < kLayers; ++i) {
    contours_[i] = stages(id::kContour[i]);
    levels_[i] = state.getRawParameterValue(id::kLevels[i]);
  }
  spare_ = stages(id::kSpare);
  for (size_t i = 0; i < kFiltered; ++i)
    filters_[i] = {state.getRawParameterValue(id::kFilter[i].type),
                   state.getRawParameterValue(id::kFilter[i].slope),
                   state.getRawParameterValue(id::kFilter[i].cutoff),
                   state.getRawParameterValue(id::kFilter[i].resonance)};
}

Patch PatchReader::Read() const {
  const auto choice = [](Value value) { return juce::roundToInt(value->load()); };
  const auto read = [](const Stages& stages, Contour& contour) {
    for (const auto& [value, stage] : stages) contour.*stage = value->load();
    contour.hits = std::round(contour.hits);
  };
  Patch patch;
  for (const auto& [value, control] : controls_) patch.*control = value->load();
  for (size_t i = 0; i < kLayers; ++i) {
    read(contours_[i], patch.contours[i]);
    patch.levels[i] = levels_[i]->load();
  }
  read(spare_, patch.spare);
  for (size_t i = 0; i < kFiltered; ++i) {
    const auto& [type, slope, cutoff, resonance] = filters_[i];
    patch.filters[i] = {static_cast<audio::FilterType>(choice(type)),
                        static_cast<audio::FilterSlope>(choice(slope)), cutoff->load(),
                        resonance->load()};
  }
  const auto& [shape, sync, rate, run] = swing_;
  patch.swing = {rate->load(), static_cast<audio::LfoShape>(choice(shape)), choice(sync),
                 static_cast<audio::LfoRun>(choice(run))};
  patch.metal = static_cast<Metal>(choice(metal_));
  patch.material = static_cast<Material>(choice(material_));
  patch.choke = choice(choke_) != 0;
  patch.level = juce::Decibels::decibelsToGain(level_->load(), audio::kSilentDb);
  depths_.Read(patch);
  return patch;
}

}  // namespace trucks
