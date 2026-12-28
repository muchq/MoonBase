#include "domains/media/apps/fullmoon/factory_sounds.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>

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
constexpr float kAlone = -1.0f;

struct Op {
  float ratio, level;
  Contour contour;
  Wave wave = Wave::kSine;
};

audio::FactorySound Sound(const char* name, Wiring wiring, std::initializer_list<Op> operators,
                          std::initializer_list<audio::Setting> rest = {}) {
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
  settings.insert(settings.end(), rest);
  return sound;
}

}  // namespace

const std::vector<audio::FactorySound>& FactorySounds() {
  static const std::vector<audio::FactorySound> kSounds{
      {"Init", {}},
      // A body and a tine, each a pair.
      Sound("Electric Piano", kTwoPairs,
            {{1.0f, 1.0f, {0.001f, 3.5f, 0.0f, 0.35f}},
             {1.0f, 0.36f, {0.001f, 1.8f, 0.0f, 0.3f}},
             {1.002f, 0.75f, {0.001f, 2.5f, 0.0f, 0.35f}},
             {14.0f, 0.3f, {0.001f, 0.35f, 0.0f, 0.2f}}},
            {{id::kVelocity, 0.85f}, {id::kSwing[0].rate, 4.5f}, {"lfo_spread", 0.35f}}),
      Sound("Bright Keys", kTwoPairs,
            {{1.0f, 1.0f, {0.001f, 2.5f, 0.15f, 0.3f}},
             {2.0f, 0.42f, {0.001f, 1.2f, 0.1f, 0.3f}},
             {1.004f, 0.9f, {0.001f, 2.0f, 0.1f, 0.3f}},
             {5.0f, 0.36f, {0.001f, 0.7f, 0.05f, 0.2f}}},
            {{id::kVelocity, 0.8f}, {id::kSpread, 0.6f}}),
      Sound("Clav", kStack,
            {{1.0f, 1.0f, {0.001f, 1.4f, 0.0f, 0.08f}},
             {3.0f, 0.5f, {0.001f, 0.9f, 0.1f, 0.08f}},
             {1.0f, 0.4f, {0.001f, 0.3f, 0.0f, 0.08f}},
             {1.0f, 0.0f, {}}},
            {{id::kVelocity, 0.8f}}),
      Sound("Tubular Bells", kTwoPairs,
            {{1.0f, 0.95f, {0.001f, 7.0f, 0.0f, 3.0f}},
             {3.5f, 0.42f, {0.001f, 5.0f, 0.0f, 3.0f}},
             {1.003f, 0.7f, {0.001f, 5.0f, 0.0f, 2.5f}},
             {3.5f, 0.5f, {0.001f, 1.6f, 0.0f, 1.5f}}},
            {{id::kSpread, 0.8f}}),
      Sound("Glass", kPairAndTwo,
            {{2.0f, 0.8f, {0.004f, 2.5f, 0.0f, 1.2f}},
             {5.003f, 0.45f, {0.002f, 1.4f, 0.0f, 0.9f}},
             {1.0f, 0.8f, {0.004f, 3.5f, 0.0f, 1.5f}},
             {7.07f, 0.3f, {0.001f, 0.9f, 0.0f, 0.6f}}},
            {{id::kSpread, 0.9f}}),
      Sound("Marimba", kTwoPairs,
            {{1.0f, 1.0f, {0.001f, 0.9f, 0.0f, 0.3f}},
             {4.0f, 0.3f, {0.001f, 0.12f, 0.0f, 0.1f}},
             {4.0f, 0.45f, {0.001f, 0.25f, 0.0f, 0.2f}},
             {9.0f, 0.3f, {0.001f, 0.05f, 0.0f, 0.05f}}}),
      Sound("Koto Pluck", kTwoBranches,
            {{1.0f, 1.0f, {0.001f, 1.6f, 0.0f, 0.5f}},
             {3.0f, 0.38f, {0.001f, 0.5f, 0.0f, 0.3f}},
             {1.0f, 0.36f, {0.001f, 0.9f, 0.0f, 0.3f}},
             {7.0f, 0.4f, {0.001f, 0.08f, 0.0f, 0.1f}}},
            {{id::kSpread, 0.7f}}),
      Sound("Trance Pluck", kTwoPairs,
            {{1.0f, 1.0f, {0.001f, 0.5f, 0.0f, 0.25f}},
             {1.0f, 0.55f, {0.001f, 0.22f, 0.0f, 0.2f}},
             {1.006f, 1.0f, {0.001f, 0.5f, 0.0f, 0.25f}},
             {2.0f, 0.48f, {0.001f, 0.16f, 0.0f, 0.2f}}},
            {{id::kFeedback, 0.55f}, {id::kSpread, 0.7f}}),
      Sound("Organ", kAll,
            {{0.5f, 0.8f, {0.004f, 0.6f, 1.0f, 0.06f}},
             {1.0f, 0.85f, {0.004f, 0.6f, 1.0f, 0.06f}},
             {2.0f, 0.6f, {0.004f, 0.6f, 1.0f, 0.06f}},
             {6.0f, 0.5f, {0.001f, 0.3f, 0.3f, 0.05f}}},
            {{id::kVelocity, 0.0f},
             {id::kSwing[0].rate, 6.4f},
             {"lfo_spread", 0.4f},
             {"lfo_tune", 0.05f}}),
      Sound("Brass", kPairOnStack,
            {{1.0f, 1.0f, {0.05f, 0.6f, 0.85f, 0.2f}},
             {1.0f, 0.46f, {0.09f, 0.7f, 0.75f, 0.2f}},
             {1.0f, 0.18f, {0.12f, 0.6f, 0.6f, 0.2f}},
             {1.002f, 0.18f, {0.06f, 0.5f, 0.5f, 0.2f}}},
            {{id::kFeedback, 0.5f}, {id::kSpread, 0.3f}}),
      Sound("Warm Pad", kTwoPairs,
            {{1.0f, 1.0f, {0.8f, 2.0f, 0.9f, 1.8f}},
             {1.0f, 0.34f, {1.5f, 2.0f, 0.7f, 1.8f}},
             {1.004f, 0.95f, {1.0f, 2.0f, 0.9f, 1.8f}},
             {2.0f, 0.26f, {2.0f, 2.0f, 0.7f, 1.8f}}},
            {{id::kSpread, 0.9f}, {id::kSwing[0].rate, 0.3f}, {"lfo_level_2", 0.08f}}),
      Sound("Hollow Lead", kStackAndOne,
            {{1.0f, 1.0f, {0.01f, 0.5f, 0.9f, 0.15f}},
             {2.0f, 0.48f, {0.001f, 0.8f, 0.8f, 0.15f}},
             {1.0f, 0.2f, {0.001f, 0.6f, 0.5f, 0.15f}},
             {4.0f, 0.3f, {0.001f, 0.2f, 0.4f, 0.1f}}},
            {{id::kGlide, 0.04f},
             {id::kLevel, kAlone},
             {id::kSwing[0].rate, 5.5f},
             {"lfo_tune", 0.12f},
             {id::kSpread, 0.2f}}),
      Sound("Solid Bass", kStack,
            {{1.0f, 1.0f, {0.001f, 0.9f, 0.6f, 0.08f}},
             {2.0f, 0.46f, {0.001f, 0.5f, 0.45f, 0.08f}},
             {1.0f, 0.36f, {0.001f, 0.25f, 0.4f, 0.05f}},
             {5.0f, 0.3f, {0.001f, 0.05f, 0.0f, 0.05f}}},
            {{id::kSpread, 0.0f}, {id::kLevel, kAlone}, {id::kFeedback, 0.3f}}),
      Sound("House Bass", kTwoBranches,
            {{1.0f, 1.0f, {0.001f, 0.5f, 0.35f, 0.07f}},
             {2.0f, 0.5f, {0.001f, 0.45f, 0.4f, 0.07f}},
             {3.0f, 0.46f, {0.001f, 0.2f, 0.25f, 0.05f}},
             {1.0f, 0.36f, {0.001f, 0.1f, 0.0f, 0.05f}}},
            {{id::kSpread, 0.0f}, {id::kLevel, kAlone}}),
      // The kick has the beat. Each note of this is as short as the last.
      Sound("Psy Bass", kStack,
            {{1.0f, 1.0f, {0.001f, 0.4f, 0.0f, 0.02f}},
             {2.0f, 0.58f, {0.001f, 0.16f, 0.3f, 0.02f}},
             {1.0f, 0.4f, {0.001f, 0.04f, 0.1f, 0.02f}},
             {1.0f, 0.0f, {}}},
            {{id::kSpread, 0.0f}, {id::kLevel, kAlone}, {id::kVelocity, 0.3f}}),
      // A plain low sine under the pair that growls.
      Sound("Growl Bass", kPairAndTwo,
            {{1.0f, 0.95f, {0.002f, 0.5f, 0.95f, 0.1f}},
             {1.0f, 0.0f, {}},
             {1.0f, 1.0f, {0.002f, 0.5f, 0.9f, 0.1f}},
             {2.0f, 0.6f, {0.002f, 0.5f, 1.0f, 0.1f}}},
            {{id::kSpread, 0.0f},
             {id::kLevel, kAlone},
             {id::kFeedback, 0.75f},
             {id::kSwing[0].sync, 11},  // 1/8.
             {id::kSwing[0].rate, 5.8f},
             {"lfo_level_4", 0.3f},
             {"lfo_feedback", 0.2f}}),
      Sound("Reed Organ", kAll,
            {{1.0f, 0.8f, {0.03f, 0.6f, 1.0f, 0.1f}, Wave::kHalf},
             {1.004f, 0.7f, {0.03f, 0.6f, 1.0f, 0.1f}, Wave::kSquare},
             {2.0f, 0.5f, {0.03f, 0.6f, 1.0f, 0.1f}, Wave::kHalf},
             {3.0f, 0.35f, {0.03f, 0.6f, 1.0f, 0.1f}, Wave::kTriangle}},
            {Filter(FilterChoice::kLowPass),
             {id::kCutoff, 2800.0f},
             {id::kDrive, 4.0f},
             {id::kVelocity, 0.0f},
             {"lfo_spread", 0.3f}}),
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
      Sound("Ladder Lead", kTwoPairs,
            {{1.0f, 1.0f, {0.004f, 0.5f, 0.9f, 0.12f}, Wave::kSaw},
             {1.0f, 0.0f, {}},
             {1.008f, 0.9f, {0.004f, 0.5f, 0.9f, 0.12f}, Wave::kSquare},
             {2.0f, 0.25f, {0.001f, 0.25f, 0.2f, 0.1f}}},
            {Filter(FilterChoice::kLowPass),
             {id::kCutoff, 1900.0f},
             {id::kResonance, 0.45f},
             {id::kDrive, 9.0f},
             {id::kLevel, kAlone},
             {id::kGlide, 0.05f},
             {id::kSpread, 0.2f},
             {id::kSwing[0].rate, 5.5f},
             {"lfo_tune", 0.1f}}),
      Sound("Wobble Bass", kTwoPairs,
            {{1.0f, 1.0f, {0.002f, 0.5f, 1.0f, 0.08f}, Wave::kSaw},
             {1.0f, 0.3f, {0.002f, 0.5f, 0.9f, 0.08f}},
             {0.5f, 0.4f, {0.002f, 0.5f, 1.0f, 0.08f}},
             {1.0f, 0.0f, {}}},
            {Filter(FilterChoice::kLowPass),
             {id::kCutoff, 1200.0f},
             {id::kKeyTrack, 0.0f},
             {id::kResonance, 0.4f},
             {id::kDrive, 10.0f},
             {id::kSpread, 0.0f},
             {id::kLevel, kAlone},
             {id::kSwing[0].sync, 8},  // 1/4.
             {id::kSwing[0].rate, 2.9f},
             {"lfo_cutoff", 1.8f}}),
  };
  return kSounds;
}

}  // namespace fullmoon
