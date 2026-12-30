#ifndef DOMAINS_MEDIA_LIBS_AUDIO_PLUGIN_FX_IDS_H
#define DOMAINS_MEDIA_LIBS_AUDIO_PLUGIN_FX_IDS_H

#include <array>

// Apart from fx.h, so that the window can name them without every plug-in carrying a reverb.
namespace audio {

// Hosts store these IDs in saved sessions and automation: never change one.
namespace fx {
inline constexpr char kDelay[] = "delay";
inline constexpr char kDelaySync[] = "delay_sync";
inline constexpr char kDelayTime[] = "delay_time";
inline constexpr char kDelayFeedback[] = "delay_feedback";
inline constexpr char kDelayPingPong[] = "delay_ping_pong";
inline constexpr char kDelayMix[] = "delay_mix";
inline constexpr char kReverb[] = "reverb";
inline constexpr char kReverbSize[] = "reverb_size";
inline constexpr char kReverbDecay[] = "reverb_decay";
inline constexpr char kReverbDamping[] = "reverb_damping";
inline constexpr char kReverbMix[] = "reverb_mix";
inline constexpr std::array kAll{kDelay,         kDelaySync,     kDelayTime, kDelayFeedback,
                                 kDelayPingPong, kDelayMix,      kReverb,    kReverbSize,
                                 kReverbDecay,   kReverbDamping, kReverbMix};
}  // namespace fx

}  // namespace audio

#endif
