#ifndef DOMAINS_MEDIA_APPS_TRUCKS_SOURCES_H
#define DOMAINS_MEDIA_APPS_TRUCKS_SOURCES_H

#include <array>
#include <cstddef>
#include <cstdint>

#include "domains/media/libs/audio/dsp/oscillator.h"

// What Trucks shapes: noise, and metal.
namespace trucks {

class Random {
 public:
  float Share();   // 0..1
  float Signed();  // -1..1

 private:
  std::uint32_t state_ = 1;
};

// A sound in stereo, as two that have nothing in common. `middle` alone is mono.
struct Wide {
  float middle = 0.0f;
  float side = 0.0f;
};

// Every sample at the top, which is white noise at 48 kHz.
inline constexpr float kSolid = 48000.0f;

// Noise that thins out into single grains, as beans in a maraca hit its wall. Each is as
// likely at any moment as at any other, which is what Cook found in his simulations of
// one: "Physically Informed Sonic Modeling", 1997.
class Grains {
 public:
  void Reset() { *this = {}; }
  // `rate` is grains a second. `colour` is from -1, dark, to 1, bright.
  Wide Next(float rate, float colour, float sample_rate, Random& random);

 private:
  struct Side {
    float low = 0.0f, high = 0.0f;
  };
  float Coloured(Side& side, float white, float colour) const;

  Side middle_, side_;
  // Slow to work out, and for these.
  float sample_rate_ = 0.0f, rate_ = 0.0f;
  float dark_ = 0.0f, bright_ = 0.0f, loud_ = 0.0f;
};

enum class Metal : std::uint8_t { k808, k606, kBell, kRing };
inline constexpr std::array<const char*, 4> kMetals{"808", "606", "Cowbell", "Ring"};

// The square waves behind each, in Hz.
//
// The 808's are from Werner, Abel and Smith, "The TR-808 Cymbal: a Physically-Informed,
// Circuit-Bendable, Digital Model", 2014. The last two also make its cowbell. The 606's
// follow from the resistors and capacitors in its service manual.
inline constexpr size_t kSquares = 6;
inline constexpr std::array<float, kSquares> k808Hz{205.3f, 369.6f, 304.4f, 522.7f, 800.0f, 540.0f};
inline constexpr std::array<float, kSquares> k606Hz{246.4f, 308.0f, 367.0f, 418.2f, 440.4f, 627.2f};

// Square waves that fit no scale. Ring is the 808's in pairs, each multiplying the other.
class Cluster {
 public:
  // Starts each wave anywhere, as they never stop in the machines.
  void Scatter(Random& random);
  // `ratio` is how many times faster than those above.
  Wide Next(Metal metal, float ratio, float sample_rate);

 private:
  std::array<audio::Oscillator, kSquares> squares_;
};

}  // namespace trucks

#endif
