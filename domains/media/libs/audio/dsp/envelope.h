#ifndef DOMAINS_MEDIA_LIBS_AUDIO_DSP_ENVELOPE_H
#define DOMAINS_MEDIA_LIBS_AUDIO_DSP_ENVELOPE_H

#include <cstdint>

namespace audio {

// Attack, decay to sustain, release. Every stage is an exponential approach.
class Envelope {
 public:
  struct Settings {
    float attack_s;
    float decay_s;
    float sustain;  // 0..1
    float release_s;

    bool operator==(const Settings&) const = default;
  };

  void Reset();
  void Gate(bool on);
  float Next(const Settings& settings, float sample_rate);
  bool idle() const { return stage_ == Stage::kIdle; }

 private:
  enum class Stage : std::uint8_t { kIdle, kAttack, kDecay, kRelease };
  Stage stage_ = Stage::kIdle;
  float level_ = 0.0f;
};

}  // namespace audio

#endif
