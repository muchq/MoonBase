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
  kAll
};

audio::Setting Filter(FilterChoice type) { return {id::kFilterType, static_cast<float>(type)}; }

audio::Setting Shape(size_t lfo, LfoShape shape) {
  return {id::kSwing[lfo].shape, static_cast<float>(shape)};
}

// Loud, for a sound that is played a note at a time.
constexpr float kAlone = 0.0f;

std::vector<audio::Setting> Mono(std::vector<audio::Setting> settings) {
  settings.push_back({id::kSpread, 0.0f});
  settings.push_back({id::kLevel, kAlone});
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
      // The basses are for neurofunk. Each has a plain sine at the bottom, and the rest
      // starts an octave up, where it can move without cancelling that.
      // Two saws that drift apart.
      Sound("Reese Bass", kPairAndTwo,
            {{1.0f, 0.8f, {0.002f, 0.5f, 1.0f, 0.06f}},
             {2.014f, 0.75f, {0.002f, 0.5f, 1.0f, 0.06f}, Wave::kSaw},
             {1.99f, 0.75f, {0.002f, 0.5f, 1.0f, 0.06f}, Wave::kSaw},
             {2.0f, 0.3f, {0.002f, 0.5f, 1.0f, 0.06f}}},
            Mono({Filter(FilterChoice::kLowPass),
                  {id::kCutoff, 2200.0f},
                  {id::kKeyTrack, 0.0f},
                  {id::kResonance, 0.25f},
                  {id::kDrive, 10.0f},
                  Shape(0, LfoShape::kPerlin),
                  {id::kSwing[0].rate, 0.6f},
                  {"lfo_cutoff", 1.8f}})),
      // The modulator is a saw, and the filter distorts what it makes.
      Sound("Neuro Bass", kPairAndTwo,
            {{1.0f, 0.8f, {0.002f, 0.5f, 1.0f, 0.06f}},
             {1.0f, 0.0f, {0.002f, 0.5f, 1.0f, 0.06f}},
             {2.0f, 0.9f, {0.002f, 0.5f, 1.0f, 0.06f}},
             {2.0f, 0.5f, {0.002f, 0.5f, 1.0f, 0.06f}, Wave::kSaw}},
            Mono({Filter(FilterChoice::kLowPass),
                  {id::kCutoff, 5500.0f},
                  {id::kKeyTrack, 0.0f},
                  {id::kResonance, 0.2f},
                  {id::kDrive, 9.0f},
                  {id::kFeedback, 0.4f},
                  {id::kSwing[0].sync, 8},
                  {id::kSwing[0].rate, 2.9f},
                  {"lfo_level_4", 0.35f},
                  Shape(1, LfoShape::kSmooth),
                  {id::kSwing[1].sync, 11},
                  {id::kSwing[1].rate, 5.8f},
                  {"lfo_2_cutoff", 0.8f}})),
      // A resonance that sweeps twice as fast as the wave opens is nearly a vowel.
      Sound("Talking Bass", kPairAndTwo,
            {{1.0f, 0.8f, {0.002f, 0.5f, 1.0f, 0.06f}},
             {1.0f, 0.0f, {0.002f, 0.5f, 1.0f, 0.06f}},
             {2.0f, 0.9f, {0.002f, 0.5f, 1.0f, 0.06f}, Wave::kHalf},
             {4.0f, 0.45f, {0.002f, 0.5f, 1.0f, 0.06f}}},
            Mono({Filter(FilterChoice::kLowPass),
                  {id::kCutoff, 3200.0f},
                  {id::kKeyTrack, 0.0f},
                  {id::kResonance, 0.55f},
                  {id::kDrive, 8.0f},
                  {id::kSwing[0].sync, 11},
                  {id::kSwing[0].rate, 5.8f},
                  {"lfo_cutoff", 1.5f},
                  {id::kSwing[1].sync, 5},
                  {id::kSwing[1].rate, 1.45f},
                  {"lfo_2_level_4", 0.3f}})),
      Sound("Growl Bass", kPairAndTwo,
            {{1.0f, 0.8f, {0.002f, 0.5f, 1.0f, 0.06f}},
             {1.0f, 0.0f, {0.002f, 0.5f, 1.0f, 0.06f}},
             {2.0f, 1.0f, {0.002f, 0.5f, 1.0f, 0.06f}},
             {2.0f, 0.65f, {0.002f, 0.5f, 1.0f, 0.06f}}},
            Mono({Filter(FilterChoice::kLowPass),
                  {id::kCutoff, 7000.0f},
                  {id::kKeyTrack, 0.0f},
                  {id::kResonance, 0.1f},
                  {id::kDrive, 12.0f},
                  {id::kFeedback, 0.7f},
                  {id::kSwing[0].sync, 11},
                  {id::kSwing[0].rate, 5.8f},
                  {"lfo_level_4", 0.35f},
                  {"lfo_feedback", 0.25f}})),
      // A new timbre each sixteenth.
      Sound("Machine Bass", kPairAndTwo,
            {{1.0f, 0.85f, {0.002f, 0.5f, 1.0f, 0.06f}},
             {1.0f, 0.0f, {0.002f, 0.5f, 1.0f, 0.06f}},
             {2.0f, 0.75f, {0.002f, 0.5f, 1.0f, 0.06f}, Wave::kSquare},
             {6.0f, 0.45f, {0.002f, 0.5f, 1.0f, 0.06f}, Wave::kSquare}},
            Mono({Filter(FilterChoice::kLowPass),
                  {id::kCutoff, 3500.0f},
                  {id::kKeyTrack, 0.0f},
                  {id::kResonance, 0.35f},
                  {id::kDrive, 10.0f},
                  Shape(0, LfoShape::kRandom),
                  {id::kSwing[0].sync, 14},
                  {id::kSwing[0].rate, 11.6f},
                  {"lfo_ratio_4", 1.0f},
                  {"lfo_cutoff", 1.0f}})),
      Sound("Twisted Bass", kPairAndTwo,
            {{1.0f, 0.8f, {0.002f, 0.5f, 1.0f, 0.06f}},
             {1.0f, 0.0f, {0.002f, 0.5f, 1.0f, 0.06f}},
             {2.0f, 0.9f, {0.002f, 0.5f, 1.0f, 0.06f}, Wave::kTriangle},
             {2.0f, 0.6f, {0.002f, 0.5f, 1.0f, 0.06f}, Wave::kHalf}},
            Mono({Filter(FilterChoice::kLowPass),
                  {id::kCutoff, 6500.0f},
                  {id::kKeyTrack, 0.0f},
                  {id::kResonance, 0.3f},
                  {id::kDrive, 12.0f},
                  Shape(0, LfoShape::kSawDown),
                  {id::kSwing[0].sync, 8},
                  {id::kSwing[0].rate, 2.9f},
                  {"lfo_level_4", 0.4f},
                  Shape(1, LfoShape::kWalk),
                  {id::kSwing[1].sync, 11},
                  {id::kSwing[1].rate, 5.8f},
                  {"lfo_2_resonance", 0.15f}})),
      // Half a ratio puts partials between those of the note.
      Sound("Metal Bass", kPairAndTwo,
            {{1.0f, 0.8f, {0.002f, 0.5f, 1.0f, 0.06f}},
             {1.0f, 0.0f, {0.002f, 0.5f, 1.0f, 0.06f}},
             {2.0f, 0.9f, {0.002f, 0.5f, 1.0f, 0.06f}},
             {3.5f, 0.65f, {0.002f, 0.5f, 1.0f, 0.06f}}},
            Mono({Filter(FilterChoice::kLowPass),
                  {id::kCutoff, 6500.0f},
                  {id::kKeyTrack, 0.0f},
                  {id::kResonance, 0.1f},
                  {id::kDrive, 14.0f},
                  {id::kFeedback, 0.5f},
                  Shape(0, LfoShape::kTriangle),
                  {id::kSwing[0].sync, 5},
                  {id::kSwing[0].rate, 1.45f},
                  {"lfo_level_4", 0.4f},
                  Shape(1, LfoShape::kCoin),
                  {id::kSwing[1].sync, 14},
                  {id::kSwing[1].rate, 11.6f},
                  {"lfo_2_cutoff", 0.9f}})),
      // Quiet enough above to leave the drums room.
      Sound("Roller Bass", kPairAndTwo,
            {{1.0f, 0.8f, {0.002f, 0.5f, 1.0f, 0.06f}},
             {1.0f, 0.0f, {0.002f, 0.5f, 1.0f, 0.06f}},
             {2.0f, 0.95f, {0.002f, 0.5f, 1.0f, 0.06f}, Wave::kTriangle},
             {2.0f, 0.5f, {0.002f, 0.5f, 1.0f, 0.06f}}},
            Mono({Filter(FilterChoice::kLowPass),
                  {id::kCutoff, 750.0f},
                  {id::kKeyTrack, 0.0f},
                  {id::kResonance, 0.2f},
                  {id::kDrive, 8.0f},
                  Shape(0, LfoShape::kTriangle),
                  {id::kSwing[0].sync, 8},
                  {id::kSwing[0].rate, 2.9f},
                  {"lfo_cutoff", 2.4f}})),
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
