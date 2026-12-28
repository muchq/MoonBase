#ifndef DOMAINS_MEDIA_APPS_TRUCKS_SHELL_H
#define DOMAINS_MEDIA_APPS_TRUCKS_SHELL_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace trucks {

enum class Material : std::uint8_t { kDrum, kPlate, kBar, kCan };
inline constexpr std::array<const char*, 4> kMaterials{"Drum", "Plate", "Bar", "Can"};

inline constexpr size_t kMostModes = 8;

// What it rings at, as multiples of the lowest.
//
// Drum, plate and bar are the ideal ones: a skin held at its rim, and a round plate and a
// thin bar held nowhere. The can is Cook's, from the Synthesis ToolKit.
std::span<const float> Modes(Material material);

// Something hollow that whatever goes in sets ringing.
class Shell {
 public:
  void Reset() { *this = {}; }
  // `ring_s` is how long its lowest mode takes to fall by 60 dB. The others are quicker.
  // Always within +/- 1.
  float Next(float in, Material material, float hz, float ring_s, float sample_rate);

 private:
  using Each = std::array<float, kMostModes>;
  void Tune(Material material, float hz, float ring_s, float sample_rate);

  // The modes side by side, each of them audio::Poles, for the compiler to do together.
  Each band_{}, low_{};
  Each gain_{}, pitch_{}, back_{}, scale_{};
  struct Tuning {
    Material material = Material::kDrum;
    float hz = 0.0f, ring_s = 0.0f, sample_rate = 0.0f;
    bool operator==(const Tuning&) const = default;
  };
  Tuning tuning_;        // What those are for.
  int until_tuned_ = 0;  // Samples. Working the modes out is slow, so it isn't done for each.
};

}  // namespace trucks

#endif
