#ifndef DOMAINS_MEDIA_LIBS_AUDIO_DSP_SONG_H
#define DOMAINS_MEDIA_LIBS_AUDIO_DSP_SONG_H

#include <array>
#include <optional>
#include <span>

namespace audio {

// Where the host's song is, counted in quarter notes.
struct Song {
  double bpm = 120.0;
  double bar = 4.0;
  std::optional<double> position;  // Only while it plays.
};

struct NoteLength {
  const char* name;
  const char* label;      // Short enough for a button.
  double quarters = 0.0;  // Or in bars, bars.
  bool in_bars = false;

  double In(const Song& song) const { return in_bars ? quarters * song.bar : quarters; }
};

// What an LFO or an echo can last. Projects store the order: only add to the end.
inline constexpr std::array<NoteLength, 19> kNoteLengths{{
    {"Off", "Off"},
    {"4 bars", "4 bars", 4.0, true},
    {"2 bars", "2 bars", 2.0, true},
    {"1 bar", "1 bar", 1.0, true},
    {"1/2 dotted", "1/2D", 3.0},
    {"1/2", "1/2", 2.0},
    {"1/2 triplet", "1/2T", 4.0 / 3.0},
    {"1/4 dotted", "1/4D", 1.5},
    {"1/4", "1/4", 1.0},
    {"1/4 triplet", "1/4T", 2.0 / 3.0},
    {"1/8 dotted", "1/8D", 0.75},
    {"1/8", "1/8", 0.5},
    {"1/8 triplet", "1/8T", 1.0 / 3.0},
    {"1/16 dotted", "1/16D", 0.375},
    {"1/16", "1/16", 0.25},
    {"1/16 triplet", "1/16T", 1.0 / 6.0},
    {"1/32 dotted", "1/32D", 0.1875},
    {"1/32", "1/32", 0.125},
    {"1/32 triplet", "1/32T", 1.0 / 12.0},
}};

// The notes an echo can last. Two bars and more are too long. Projects store the order.
inline constexpr std::span kEchoLengths = std::span(kNoteLengths).subspan(3);

}  // namespace audio

#endif
