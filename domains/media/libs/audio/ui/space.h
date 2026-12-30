#ifndef DOMAINS_MEDIA_LIBS_AUDIO_UI_SPACE_H
#define DOMAINS_MEDIA_LIBS_AUDIO_UI_SPACE_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <cstdint>
#include <memory>

#include "domains/media/libs/audio/ui/backdrop.h"
#include "domains/media/libs/audio/ui/poster.h"

// Deep Space, for the synths that wear it.
namespace audio {

// Its pictures and colours. Every open editor shares them.
struct Space {
  // Each source has a colour of its own, and one like it to read on a card.
  juce::Colour lfo;
  juce::Colour lfo_text;
  juce::Colour envelope;
  juce::Colour envelope_text;
  juce::Colour second_envelope;
  juce::Colour velocity;
  juce::Colour wheel;
  // The curves in the window, over the nebula.
  juce::Colour veil;  // The envelope, further off.
  juce::Colour mist;
  look::Backdrop nebula;
  juce::Image planet;
};
struct DaySpace final : Space {
  DaySpace();
};
struct NightSpace final : Space {
  NightSpace();
};

// Where the moons are, written as the sound plays. One stands for each voice.
struct Moons {
  static constexpr int kMost = 8;

  std::atomic<float> phase{0.0f};     // The LFO's place in its cycle, 0..1.
  std::atomic<std::uint32_t> out{1};  // A bit for each that shows.
};

// The sky. The mist along the bottom is the filter's response from 20 Hz to
// 20 kHz, and the fainter bank behind it sketches one note's envelope. The
// planet stands at the cutoff, higher with more resonance, and dragging it sets
// both. Its moons go round once for each cycle of the LFO.
//
// It reads the parameters "filter_type", "filter_slope", "cutoff", "resonance",
// "attack", "decay", "sustain" and "release". `moons` and `space` must outlive it.
std::unique_ptr<juce::Component> CreateSpaceScene(juce::AudioProcessorValueTreeState& state,
                                                  const Moons& moons, const Space& space);

// For their About. `space` must outlive them.
//
// A moon inside a ring that hums, and rings out when it is clicked.
Poster MoonPoster(const juce::String& line, const Space& space);
// The planet with all of its moons, which a click throws outwards.
Poster PlanetPoster(const juce::String& line, const Space& space);

}  // namespace audio

#endif
