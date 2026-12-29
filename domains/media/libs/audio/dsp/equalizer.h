#ifndef DOMAINS_MEDIA_LIBS_AUDIO_DSP_EQUALIZER_H
#define DOMAINS_MEDIA_LIBS_AUDIO_DSP_EQUALIZER_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <tuple>

#include "domains/media/libs/audio/dsp/amplitude.h"
#include "domains/media/libs/audio/dsp/filter.h"
#include "domains/media/libs/audio/dsp/poles.h"

namespace audio {

// Which side a shelf raises or a cut removes is in its name.
enum class BandShape : std::uint8_t { kBell, kLowShelf, kHighShelf, kLowCut, kHighCut };

inline constexpr bool IsCut(BandShape shape) {
  return shape == BandShape::kLowCut || shape == BandShape::kHighCut;
}

// What a width comes to as a Q, which is also how high a cut is at its corner, and back.
double SharpnessOf(double octaves);
double OctavesOf(double sharpness);

// What both sides have in common, and what sets them apart.
enum class StereoPart : std::uint8_t { kMid, kSide };

struct EqualizerBand {
  BandShape shape = BandShape::kBell;
  FilterSlope slope = FilterSlope::k12;  // Of a cut.
  bool on = true;
  // A band on both is one on the left and right alike. Mono is all mid.
  bool on_mid = true, on_side = true;
  float hz = 1000.0f;    // A bell's middle, half way up a shelf, or a cut's corner.
  float gain_db = 0.0f;  // Of a bell or a shelf.
  // A bell's, between where it has half its gain. A cut or a shelf bends as sharply
  // as it can without a bump at kSmooth, and has one if it is narrower.
  float octaves = 1.0f;

  static constexpr float kSmooth = 1.9f;

  // How much further the gain of a bell or a shelf goes, up or down, as what is in the band
  // gets loud. It sets off at the threshold, for the height of a tone, and is there SpanDb
  // over it. A cut has no gain to move.
  float range_db = 0.0f;
  float threshold_db = -24.0f;
  // Long enough that by itself it never makes a louder sound come out quieter. Bands that overlap
  // add up, and can.
  float SpanDb() const { return std::max(12.0f, 1.5f * std::abs(range_db)); }

  bool operator==(const EqualizerBand&) const = default;
};

struct EqualizerSettings {
  static constexpr size_t kBands = 4;

  std::array<EqualizerBand, kBands> bands;
  float output_db = 0.0f;
  bool bypassed = false;

  bool operator==(const EqualizerSettings&) const = default;
};

// Two poles and two zeros, as a state-variable filter whose parts are added to the
// sound: `dry` of it, and so much of the low and band outputs. Any of these can move
// while it plays and it stays stable, as long as pitch and damping are above 0.
struct EqualizerStage {
  double pitch = 1.0, damping = 1.0, dry = 1.0, low = 0.0, band = 0.0;

  // Whether it leaves the sound alone.
  bool Idle() const { return dry == 1.0 && low == 0.0 && band == 0.0; }
  void Rest() { dry = 1.0, low = 0.0, band = 0.0; }
  bool operator==(const EqualizerStage&) const = default;
};

// A cut of 48 dB an octave takes them all, and anything else leaves some idle.
using EqualizerStages = std::array<EqualizerStage, 4>;

// The filters for a band. They follow the textbook curve up to the top of the range,
// where plain ones get narrower.
EqualizerStages DesignBand(const EqualizerBand& band, float sample_rate);

// What the bands do to each frequency, worked out from the filters that do it.
class EqualizerCurve {
 public:
  EqualizerCurve(const EqualizerSettings& settings, float sample_rate);
  // All of them together on that part, without the output level.
  float Db(StereoPart part, float hz) const;
  // One by itself, on whichever part it is.
  float Db(size_t band, float hz) const;

 private:
  EqualizerSettings settings_;
  std::array<EqualizerStages, EqualizerSettings::kBands> bands_;
  float sample_rate_;
};

// Bands in a row, with no delay. With all of them flat, what comes out is what went in,
// to the last bit.
class Equalizer {
 public:
  void Prepare(float sample_rate);
  // Forgets the sound, and starts at the next settings instead of moving to them.
  void Reset();

  // In place. `right` is null for mono.
  void Process(const EqualizerSettings& settings, float* left, float* right, int samples);

  // How far a band has gone of its range, in dB, as of the last sample.
  float MovedDb(size_t band) const { return static_cast<float>(bands_[band].mover.db()); }

  // How many seconds a full-scale sound takes to fall by 60 dB once it stops, even if it
  // only now moved to these settings.
  static double Tail(const EqualizerSettings& settings, float sample_rate);

 private:
  static constexpr int kMostInterval = 64;

  // Hears how loud the sound is where a band works, and moves its gain. It hears what
  // comes in, so that no band is moved by what another does.
  class Mover {
   public:
    void Prepare(float sample_rate, int interval);
    void Reset();
    void Hear(const EqualizerBand& band, const double* left, const double* right, int samples);
    // Moves for an interval, by what was heard since the last. False if it stayed put.
    bool Move(const EqualizerBand& band);
    double db() const { return db_; }

   private:
    // How it listens, for the band it was last given.
    void Tune(const EqualizerBand& band);

    float sample_rate_ = 48000.0f;
    double attack_ = 1.0, release_ = 1.0;
    EqualizerBand tuned_;
    float pitch_ = 0.0f, damping_ = 0.0f;
    std::array<std::array<Poles, 2>, 2> poles_;
    Amplitude amplitude_;
    float loudest_ = 0.0f;
    double db_ = 0.0;
  };

  // Moves to a target in straight lines, one for each interval, so that it is the same
  // in any blocks. It sets off as gently as it arrives, by way of `eased`.
  struct Glide {
    double now = 0.0, next = 0.0, eased = 0.0;
    void Snap(double target) { now = next = eased = target; }
    void Aim(double target, double share);
  };
  struct State {
    double band = 0.0, low = 0.0;
  };
  struct Band {
    EqualizerBand target;
    // What DesignBand is given on the way there, the frequency and width in octaves.
    double pitch = 0.0, gain_db = 0.0, width = 0.0;
    // For the mid and the side. They stay the same for a band on both.
    struct Way {
      EqualizerStages now, next, eased;
    };
    std::array<Way, 2> ways;
    Mover mover;
    bool moving = false;
    bool alike = true;   // Whether the two ways are the same.
    bool still = false;  // Whether each goes from where it is to the same place.
    // Of the left and right, or while the two ways differ, of the mid and side.
    std::array<std::array<State, std::tuple_size_v<EqualizerStages>>, 2> states;
    bool apart = false;
  };

  // For the mid and the side.
  std::array<EqualizerStages, 2> Designs(const EqualizerBand& band) const;
  // Where to be at the end of the next interval.
  void Aim(const EqualizerSettings& settings);
  void Aim(Band& band, const EqualizerBand& target);
  // Part of an interval, from `at_`. `right` is null for mono.
  void Run(Band& band, double* left, double* right, int samples) const;
  void Run(const EqualizerStage& now, const EqualizerStage& next, State& state, double* sound,
           int samples) const;

  float sample_rate_ = 48000.0f;
  int interval_ = 16;
  int at_ = 0;  // Into the interval.
  double share_ = 1.0;
  bool fresh_ = true;
  std::array<Band, EqualizerSettings::kBands> bands_;
  Glide output_, wet_;
};

}  // namespace audio

#endif
