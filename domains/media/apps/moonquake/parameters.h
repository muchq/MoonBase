#ifndef DOMAINS_MEDIA_APPS_MOONQUAKE_PARAMETERS_H
#define DOMAINS_MEDIA_APPS_MOONQUAKE_PARAMETERS_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <cstddef>

#include "domains/media/apps/moonquake/kick.h"

namespace moonquake {

// Saved sounds and automation know the controls by these, so they can never change.
namespace id {
inline constexpr char kTune[] = "tune";
inline constexpr char kDrop[] = "drop";
inline constexpr char kDropTime[] = "drop_time";
inline constexpr char kDropCurve[] = "drop_curve";
inline constexpr char kTail[] = "tail";
inline constexpr char kKeyTrack[] = "key_track";
inline constexpr char kHarmonicsType[] = "harmonics_type";
inline constexpr char kHarmonics[] = "harmonics";
inline constexpr char kAttack[] = "attack";
inline constexpr char kHold[] = "hold";
inline constexpr char kDecay[] = "decay";
inline constexpr char kDecayCurve[] = "decay_curve";
inline constexpr char kClickType[] = "click_type";
inline constexpr char kClick[] = "click";
inline constexpr char kClickTone[] = "click_tone";
inline constexpr char kClickDecay[] = "click_decay";
inline constexpr char kDriveType[] = "drive_type";
inline constexpr char kDrive[] = "drive";
inline constexpr char kVelocity[] = "velocity";
inline constexpr char kLevel[] = "level";
inline constexpr char kDipTime[] = "dip_time";
inline constexpr char kDipStart[] = "dip_start";
inline constexpr char kDipLevel[] = "dip_level";
inline constexpr char kDipRise[] = "dip_rise";
}  // namespace id

// Every control but the choices, and what it sets.
struct Dial {
  const char* id;
  float Patch::*value;
};
inline constexpr std::array kDials{
    Dial{id::kTune, &Patch::tune_hz},        Dial{id::kDrop, &Patch::drop_semitones},
    Dial{id::kDropTime, &Patch::drop_s},     Dial{id::kDropCurve, &Patch::drop_curve},
    Dial{id::kTail, &Patch::tail_semitones}, Dial{id::kHarmonics, &Patch::harmonics},
    Dial{id::kAttack, &Patch::attack_s},     Dial{id::kHold, &Patch::hold_s},
    Dial{id::kDecay, &Patch::decay_s},       Dial{id::kDecayCurve, &Patch::decay_curve},
    Dial{id::kClick, &Patch::click},         Dial{id::kClickTone, &Patch::click_hz},
    Dial{id::kClickDecay, &Patch::click_s},  Dial{id::kDrive, &Patch::drive_db},
    Dial{id::kVelocity, &Patch::velocity},   Dial{id::kLevel, &Patch::level_db},
    Dial{id::kDipTime, &Patch::dip_s},       Dial{id::kDipStart, &Patch::start},
    Dial{id::kDipLevel, &Patch::dip},        Dial{id::kDipRise, &Patch::rise_s}};

// With the nearest note, and a + or - if it is over or under, to tune a kick to the song.
juce::String PitchName(float hz);

juce::AudioProcessorValueTreeState::ParameterLayout CreateParameters();

// Reads the parameters. Looking one up is slow, so it does that once.
class PatchReader {
 public:
  explicit PatchReader(const juce::AudioProcessorValueTreeState& state);

  // Safe on any thread: it takes no lock and allocates nothing.
  Patch Read() const;

 private:
  using Value = const std::atomic<float>*;
  std::array<Value, kDials.size()> dials_;
  const Value key_track_;
  const Value overtones_;
  const Value click_type_;
  const Value drive_type_;
};

}  // namespace moonquake

#endif
