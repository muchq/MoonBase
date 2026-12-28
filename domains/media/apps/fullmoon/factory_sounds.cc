#include "domains/media/apps/fullmoon/factory_sounds.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <vector>

#include "domains/media/apps/fullmoon/patch.h"

namespace fullmoon {
namespace {

// In the order of kAlgorithms.
enum Wiring {
  kStack,
  kPairOnStack,
  kStackAndOne,
  kTwoBranches,
  kTwoPairs,
  kFan,
  kPairAndTwo,
  kAll,
  kStackOverOne
};

audio::Setting Filter(FilterChoice type) { return {id::kFilterType, static_cast<float>(type)}; }

audio::Setting Shape(size_t lfo, LfoShape shape) {
  return {id::kSwing[lfo].shape, static_cast<float>(shape)};
}

audio::Setting Once(size_t lfo) { return {id::kSwing[lfo].run, static_cast<float>(LfoRun::kOnce)}; }
audio::Setting Falling(size_t lfo) { return Shape(lfo, LfoShape::kSawDown); }

constexpr Contour kHeld{0.002f, 0.5f, 1.0f, 0.03f};

// What the basses share, unless `settings` say otherwise.
std::vector<audio::Setting> Torn(std::vector<audio::Setting> settings) {
  const std::vector<audio::Setting> shared{Filter(FilterChoice::kNotches),
                                           {id::kFilterSlope, 0},
                                           {id::kKeyTrack, 0.0f},
                                           {id::kResonance, 0.4f},
                                           {id::kDrive, 23.0f},
                                           {id::kCleanSub, 1},
                                           {id::kGlide, 0.03f},
                                           {id::kVelocity, 0.0f},
                                           {id::kSpread, 0.4f},
                                           {id::kLevel, -8.0f}};
  for (const auto& each : shared)
    if (std::ranges::none_of(settings, [&](const audio::Setting& s) { return s.id == each.id; }))
      settings.push_back(each);
  return settings;
}

struct Op {
  float ratio, level;
  Contour contour;
  Wave wave = Wave::kSine;
};

audio::FactorySound Sound(const char* name, Wiring wiring, std::initializer_list<Op> operators,
                          const std::vector<audio::Setting>& rest = {}) {
  audio::FactorySound sound{name, {{id::kAlgorithm, static_cast<float>(wiring)}}};
  auto& settings = sound.settings;
  size_t i = 0;
  for (const Op& op : operators) {
    const auto& ids = id::kOperator[i++];
    const float coarse = std::floor(op.ratio);
    settings.insert(settings.end(), {{ids.coarse, coarse},
                                     {ids.fine, op.ratio - std::max(coarse, 0.5f)},
                                     {ids.level, op.level},
                                     {ids.wave, static_cast<float>(op.wave)},
                                     {ids.attack, op.contour.attack_s},
                                     {ids.decay, op.contour.decay_s},
                                     {ids.sustain, op.contour.sustain},
                                     {ids.release, op.contour.release_s}});
  }
  settings.insert(settings.end(), rest.begin(), rest.end());
  return sound;
}

}  // namespace

const std::vector<audio::FactorySound>& FactorySounds() {
  static const std::vector<audio::FactorySound> kSounds{
      {"Init", {}},
      // The basses are for neurofunk. Each has a clean sine at the bottom, and the rest is
      // driven into moving notches and then distorted, with nothing down where that is.
      // Three saws a little apart, and one of them an octave up.
      Sound("Tearing Reese Bass", kAll,
            {{1.0f, 0.72f, kHeld},
             {1.0f, 0.8f, kHeld, Wave::kSaw},
             {1.012f, 0.8f, kHeld, Wave::kSaw},
             {1.976f, 0.55f, kHeld, Wave::kSaw}},
            Torn({{id::kCutoff, 520.0f},
                  {id::kDistortion, 0.63f},
                  {id::kTone, 6200.0f},
                  Shape(0, LfoShape::kPerlin),
                  {id::kSwing[0].rate, 0.7f},
                  {"lfo_cutoff", 1.1f},
                  {"lfo_tone", 0.3f},
                  Shape(1, LfoShape::kSmooth),
                  {id::kSwing[1].sync, 5},
                  {id::kSwing[1].rate, 1.45f},
                  {"lfo_2_tone", 0.7f}})),
      Sound("Widow Reese Bass", kAll,
            {{1.0f, 0.85f, kHeld},
             {1.0f, 0.8f, kHeld, Wave::kSaw},
             {1.018f, 0.8f, kHeld, Wave::kSaw},
             {1.964f, 0.7f, kHeld, Wave::kSaw}},
            Torn({{id::kCutoff, 900.0f},
                  {id::kResonance, 0.2f},
                  {id::kSpread, 0.75f},
                  {id::kDistortion, 0.67f},
                  {id::kTone, 5200.0f},
                  Shape(0, LfoShape::kPerlin),
                  {id::kSwing[0].rate, 0.45f},
                  {"lfo_cutoff", 1.5f},
                  Falling(1),
                  Once(1),
                  {id::kSwing[1].rate, 3.2f},
                  {"lfo_2_tone", 1.1f}})),
      Sound("Notched FM Bass", kStackOverOne,
            {{1.0f, 0.85f, kHeld},
             {1.0f, 1.0f, kHeld},
             {1.006f, 0.62f, {0.002f, 0.2f, 0.6f, 0.03f}, Wave::kSaw},
             {3.0f, 0.45f, {0.03f, 0.2f, 0.5f, 0.03f}}},
            Torn({{id::kCutoff, 650.0f},
                  {id::kDistortion, 0.53f},
                  {id::kTone, 5600.0f},
                  Falling(0),
                  Once(0),
                  {id::kSwing[0].rate, 4.0f},
                  {"lfo_cutoff", 1.1f},
                  {"lfo_tone", 0.6f},
                  Shape(1, LfoShape::kPerlin),
                  {id::kSwing[1].rate, 0.9f},
                  {"lfo_2_tone", 0.4f},
                  {"lfo_2_level_3", 0.1f},
                  {"lfo_2_level_4", 0.15f}})),
      // Its notches climb where the others fall.
      Sound("Serpent Bass", kStackOverOne,
            {{1.0f, 0.85f, kHeld},
             {1.0f, 1.0f, kHeld, Wave::kHalf},
             {2.009f, 0.6f, kHeld},
             {1.0f, 0.5f, kHeld, Wave::kTriangle}},
            Torn({{id::kFeedback, 0.4f},
                  {id::kCutoff, 700.0f},
                  {id::kResonance, 0.3f},
                  {id::kSpread, 0.5f},
                  {id::kDistortion, 0.6f},
                  {id::kTone, 5000.0f},
                  Falling(0),
                  Once(0),
                  {id::kSwing[0].rate, 2.6f},
                  {"lfo_cutoff", -1.3f},
                  {"lfo_level_3", 0.2f},
                  Shape(1, LfoShape::kSmooth),
                  {id::kSwing[1].sync, 5},
                  {id::kSwing[1].rate, 1.45f},
                  {"lfo_2_cutoff", 0.5f},
                  {"lfo_2_tone", 0.7f},
                  {"lfo_2_level_4", 0.25f}})),
      Sound("Diver Bass", kAll,
            {{1.0f, 0.78f, kHeld},
             {1.0f, 0.8f, kHeld, Wave::kSaw},
             {1.01f, 0.8f, kHeld, Wave::kSaw},
             {1.98f, 0.55f, kHeld, Wave::kSaw}},
            Torn({{id::kCutoff, 850.0f},
                  {id::kDistortion, 0.67f},
                  {id::kTone, 3800.0f},
                  Falling(0),
                  Once(0),
                  {id::kSwing[0].rate, 2.6f},
                  {"lfo_cutoff", 1.9f},
                  {"lfo_tone", -1.35f},
                  Shape(1, LfoShape::kPerlin),
                  {id::kSwing[1].rate, 0.8f},
                  {"lfo_2_cutoff", 0.3f}})),
      // The pitch dives with it, but not the sub's.
      Sound("Deep Diver Bass", kStackOverOne,
            {{1.0f, 0.78f, kHeld},
             {1.0f, 1.0f, kHeld, Wave::kSaw},
             {1.011f, 0.45f, {0.002f, 0.2f, 0.6f, 0.03f}},
             {2.0f, 0.4f, kHeld}},
            Torn({{id::kCutoff, 1000.0f},
                  {id::kResonance, 0.25f},
                  {id::kSpread, 0.55f},
                  {id::kDistortion, 0.73f},
                  {id::kTone, 4600.0f},
                  Falling(0),
                  Once(0),
                  {id::kSwing[0].rate, 2.2f},
                  {"lfo_cutoff", 2.1f},
                  {"lfo_tone", -1.2f},
                  {"lfo_level_3", -0.15f},
                  {"lfo_fine_2", 0.09f},
                  {"lfo_fine_3", 0.09f},
                  {"lfo_fine_4", 0.18f},
                  Shape(1, LfoShape::kPerlin),
                  {id::kSwing[1].rate, 1.2f},
                  {"lfo_2_level_4", 0.25f}})),
      // Short and all midrange, to answer a bass.
      Sound("Neuro Stab", kTwoPairs,
            {{1.0f, 0.9f, {0.001f, 0.45f, 0.0f, 0.15f}, Wave::kSaw},
             {3.0f, 0.4f, {0.001f, 0.2f, 0.0f, 0.1f}},
             {1.5f, 0.8f, {0.001f, 0.4f, 0.0f, 0.15f}, Wave::kSquare},
             {1.0f, 0.4f, {0.001f, 0.25f, 0.0f, 0.1f}}},
            {Filter(FilterChoice::kBandPass),
             {id::kFilterSlope, 0},
             {id::kCutoff, 1200.0f},
             {id::kResonance, 0.4f},
             {id::kDrive, 12.0f},
             {id::kSpread, 0.6f}}),
      Sound("Cold Pluck", kTwoPairs,
            {{1.0f, 1.0f, {0.001f, 0.5f, 0.0f, 0.25f}},
             {3.5f, 0.45f, {0.001f, 0.18f, 0.0f, 0.2f}},
             {2.003f, 0.6f, {0.001f, 0.4f, 0.0f, 0.25f}},
             {7.0f, 0.4f, {0.001f, 0.1f, 0.0f, 0.1f}}},
            {{id::kSpread, 0.8f}}),
      Sound("Screech Lead", kPairOnStack,
            {{1.0f, 1.0f, {0.004f, 0.5f, 1.0f, 0.1f}},
             {1.0f, 0.45f, {0.004f, 0.5f, 1.0f, 0.1f}, Wave::kSaw},
             {2.0f, 0.3f, {0.004f, 0.5f, 1.0f, 0.1f}},
             {3.0f, 0.35f, {0.004f, 0.5f, 1.0f, 0.1f}}},
            {Filter(FilterChoice::kHighPass),
             {id::kFilterSlope, 0},
             {id::kCutoff, 400.0f},
             {id::kResonance, 0.5f},
             {id::kDrive, 12.0f},
             {id::kFeedback, 0.6f},
             {id::kLevel, -4.0f},
             {id::kGlide, 0.06f},
             {id::kSpread, 0.2f},
             {id::kSwing[0].rate, 5.5f},
             {"lfo_tune", 0.15f},
             Shape(1, LfoShape::kPerlin),
             {id::kSwing[1].rate, 1.5f},
             {"lfo_2_level_2", 0.25f}}),
      // No two seconds of it are the same.
      Sound("Dark Drone", kTwoPairs,
            {{0.5f, 0.9f, {1.5f, 2.0f, 1.0f, 3.0f}},
             {1.41f, 0.35f, {2.0f, 2.0f, 1.0f, 3.0f}},
             {1.0f, 0.7f, {2.0f, 2.0f, 1.0f, 3.0f}},
             {2.76f, 0.3f, {3.0f, 2.0f, 1.0f, 3.0f}}},
            {Filter(FilterChoice::kLowPass),
             {id::kCutoff, 1600.0f},
             {id::kDrive, 6.0f},
             {id::kSpread, 0.9f},
             Shape(0, LfoShape::kPerlin),
             {id::kSwing[0].rate, 0.2f},
             {"lfo_level_2", 0.3f},
             {"lfo_cutoff", 1.0f},
             Shape(1, LfoShape::kPerlin),
             {id::kSwing[1].rate, 0.3f},
             {"lfo_2_level_4", 0.25f},
             {"lfo_2_spread", 0.4f}}),
      // Nothing in it repeats.
      Sound("Drifting Pad", kTwoPairs,
            {{1.0f, 0.9f, {1.2f, 2.0f, 0.9f, 2.2f}, Wave::kSaw},
             {1.0f, 0.15f, {1.5f, 2.0f, 0.8f, 2.0f}},
             {1.006f, 0.9f, {1.6f, 2.0f, 0.9f, 2.2f}, Wave::kSaw},
             {2.0f, 0.2f, {2.0f, 2.0f, 0.8f, 2.0f}}},
            {Filter(FilterChoice::kLowPass),
             {id::kCutoff, 900.0f},
             {id::kResonance, 0.3f},
             {id::kSpread, 0.9f},
             Shape(0, LfoShape::kPerlin),
             {id::kSwing[0].rate, 0.4f},
             {"lfo_cutoff", 1.2f},
             Shape(1, LfoShape::kSmooth),
             {id::kSwing[1].rate, 0.7f},
             {"lfo_2_level_4", 0.15f},
             {"lfo_2_spread", 0.3f}}),
      // A body and a tine, each a pair.
      Sound("Electric Piano", kTwoPairs,
            {{1.0f, 1.0f, {0.001f, 3.5f, 0.0f, 0.35f}},
             {1.0f, 0.36f, {0.001f, 1.8f, 0.0f, 0.3f}},
             {1.002f, 0.75f, {0.001f, 2.5f, 0.0f, 0.35f}},
             {14.0f, 0.3f, {0.001f, 0.35f, 0.0f, 0.2f}}},
            {{id::kVelocity, 0.85f}, {id::kSwing[0].rate, 4.5f}, {"lfo_spread", 0.35f}}),
      Sound("Tubular Bells", kTwoPairs,
            {{1.0f, 0.95f, {0.001f, 7.0f, 0.0f, 3.0f}},
             {3.5f, 0.42f, {0.001f, 5.0f, 0.0f, 3.0f}},
             {1.003f, 0.7f, {0.001f, 5.0f, 0.0f, 2.5f}},
             {3.5f, 0.5f, {0.001f, 1.6f, 0.0f, 1.5f}}},
            {{id::kSpread, 0.8f}}),
      // Each pair is a hair apart, so the ring shimmers.
      Sound("Crystal Bell", kTwoPairs,
            {{1.0f, 0.9f, {0.001f, 6.0f, 0.0f, 3.5f}},
             {7.0f, 0.24f, {0.001f, 2.2f, 0.0f, 2.0f}},
             {4.004f, 0.4f, {0.001f, 4.0f, 0.0f, 3.0f}},
             {3.0f, 0.16f, {0.001f, 1.2f, 0.0f, 1.0f}}},
            {{id::kSpread, 0.9f},
             {id::kVelocity, 0.8f},
             {id::kSwing[0].rate, 4.0f},
             {"lfo_spread", 0.4f}}),
      Sound("Music Box", kPairAndTwo,
            {{2.0f, 0.8f, {0.001f, 1.8f, 0.0f, 1.2f}},
             {8.01f, 0.3f, {0.001f, 0.6f, 0.0f, 0.5f}},
             {4.0f, 0.55f, {0.001f, 1.0f, 0.0f, 0.8f}},
             {11.0f, 0.25f, {0.001f, 0.08f, 0.0f, 0.1f}}},
            {{id::kSpread, 0.7f}, {id::kVelocity, 0.8f}}),
      // Its overtones swell after it is struck.
      Sound("Frozen Bells", kTwoPairs,
            {{1.0f, 0.9f, {0.003f, 7.0f, 0.1f, 4.0f}},
             {3.5f, 0.22f, {0.8f, 4.0f, 0.1f, 4.0f}},
             {2.006f, 0.6f, {0.02f, 6.0f, 0.1f, 4.0f}},
             {5.0f, 0.2f, {0.001f, 3.0f, 0.1f, 3.0f}}},
            {{id::kSpread, 1.0f},
             Shape(0, LfoShape::kPerlin),
             {id::kSwing[0].rate, 0.5f},
             {"lfo_level_2", 0.12f},
             Shape(1, LfoShape::kSmooth),
             {id::kSwing[1].rate, 0.8f},
             {"lfo_2_level_4", 0.1f}}),
      Sound("Glass", kPairAndTwo,
            {{2.0f, 0.8f, {0.004f, 2.5f, 0.0f, 1.2f}},
             {5.003f, 0.45f, {0.002f, 1.4f, 0.0f, 0.9f}},
             {1.0f, 0.8f, {0.004f, 3.5f, 0.0f, 1.5f}},
             {7.07f, 0.3f, {0.001f, 0.9f, 0.0f, 0.6f}}},
            {{id::kSpread, 0.9f}}),
      // Two saws through a warm filter, with a tine for the finger.
      Sound("Velvet Pluck", kTwoPairs,
            {{1.0f, 0.9f, {0.001f, 0.9f, 0.0f, 0.5f}, Wave::kSaw},
             {1.0f, 0.3f, {0.001f, 0.3f, 0.0f, 0.3f}},
             {1.006f, 0.9f, {0.001f, 0.8f, 0.0f, 0.5f}, Wave::kSaw},
             {4.0f, 0.3f, {0.001f, 0.06f, 0.0f, 0.1f}}},
            {Filter(FilterChoice::kLowPass),
             {id::kCutoff, 2000.0f},
             {id::kResonance, 0.2f},
             {id::kDrive, 5.0f},
             {id::kSpread, 0.8f}}),
      Sound("Amber Pluck", kTwoBranches,
            {{1.0f, 1.0f, {0.001f, 1.1f, 0.0f, 0.5f}, Wave::kHalf},
             {2.0f, 0.45f, {0.001f, 0.35f, 0.0f, 0.3f}},
             {1.003f, 0.45f, {0.001f, 0.6f, 0.0f, 0.4f}},
             {5.0f, 0.35f, {0.001f, 0.07f, 0.0f, 0.1f}}},
            {{id::kSpread, 0.8f},
             {id::kVelocity, 0.8f},
             {id::kSwing[0].rate, 0.4f},
             {"lfo_spread", 0.3f}}),
      Sound("Harp Pluck", kTwoPairs,
            {{1.0f, 1.0f, {0.001f, 1.8f, 0.0f, 0.9f}, Wave::kTriangle},
             {1.0f, 0.3f, {0.001f, 0.5f, 0.0f, 0.4f}},
             {2.002f, 0.5f, {0.001f, 1.0f, 0.0f, 0.7f}, Wave::kTriangle},
             {3.0f, 0.3f, {0.001f, 0.15f, 0.0f, 0.2f}}},
            {{id::kSpread, 0.9f}, {id::kVelocity, 0.8f}}),
      Sound("Koto Pluck", kTwoBranches,
            {{1.0f, 1.0f, {0.001f, 1.6f, 0.0f, 0.5f}},
             {3.0f, 0.38f, {0.001f, 0.5f, 0.0f, 0.3f}},
             {1.0f, 0.36f, {0.001f, 0.9f, 0.0f, 0.3f}},
             {7.0f, 0.4f, {0.001f, 0.08f, 0.0f, 0.1f}}},
            {{id::kSpread, 0.7f}}),
  };
  return kSounds;
}

}  // namespace fullmoon
