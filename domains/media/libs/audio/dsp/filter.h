#ifndef DOMAINS_MEDIA_LIBS_AUDIO_DSP_FILTER_H
#define DOMAINS_MEDIA_LIBS_AUDIO_DSP_FILTER_H

#include <array>
#include <cstddef>
#include <cstdint>

#include "domains/media/libs/audio/dsp/poles.h"
#include "domains/media/libs/audio/dsp/smoothing.h"

namespace audio {

enum class FilterType : std::uint8_t { kLowPass, kHighPass, kBandPass, kNotch };

// How fast it falls, in dB per octave. A band-pass splits that between its two
// sides, and a notch gets wider instead.
enum class FilterSlope : std::uint8_t { k12, k24, k48 };

struct FilterSettings {
  FilterType type = FilterType::kLowPass;
  FilterSlope slope = FilterSlope::k12;
  float cutoff_hz = 1000.0f;
  float resonance = 0.0f;  // 0..1

  bool operator==(const FilterSettings&) const = default;
};

// Two-pole state-variable stages in a row.
class Filter {
 public:
  // Forgets the sound so far, and takes up the next type and slope at once.
  void Reset();
  // A cutoff worked out already, which is most of the work.
  struct Cutoff {
    float pitch;  // From Poles::Pitch.
  };
  // The next sample. `smoothing` is how much of a change of type or slope to
  // cover in each, so that neither clicks.
  float Process(float in, const FilterSettings& settings, float sample_rate, float smoothing) {
    return Process(in, settings, Cutoff{Poles::Pitch(settings.cutoff_hz, sample_rate)}, smoothing);
  }
  float Process(float in, const FilterSettings& settings, Cutoff cutoff, float smoothing);

  // The gain at `hz`, for drawing the curve. Near the top of the range Process
  // falls faster, by an amount that depends on the sample rate.
  static float Magnitude(float hz, const FilterSettings& settings);

 private:
  static constexpr size_t kStages = 4;
  static constexpr size_t Stages(FilterSlope slope) { return size_t{1} << static_cast<int>(slope); }

  std::array<Poles, kStages> stages_;
  std::array<Smoothed, kStages> taps_;  // How much of each stage's output is heard.
  std::array<Smoothed, 3> mix_;
  Smoothed later_damping_;
  bool snap_ = true;
  // Once a change of type or slope is over, only the stages that are heard run.
  FilterType type_ = FilterType::kLowPass;
  FilterSlope slope_ = FilterSlope::k12;
  bool settled_ = false;
};

}  // namespace audio

#endif
