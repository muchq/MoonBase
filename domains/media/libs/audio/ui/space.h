#ifndef DOMAINS_MEDIA_LIBS_AUDIO_UI_SPACE_H
#define DOMAINS_MEDIA_LIBS_AUDIO_UI_SPACE_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <cstdint>
#include <memory>

#include "domains/media/libs/audio/ui/backdrop.h"

// Deep Space in Light, for the synths that wear it.
namespace audio {

// Each source has a colour of its own.
inline const juce::Colour kLfoColour{0xff7434d8};
inline const juce::Colour kEnvelopeColour{0xffc2410c};
inline const juce::Colour kEnvelopeText{0xffa8370a};  // Darker, to read on a card.
inline const juce::Colour kSecondEnvelopeColour{0xff0f766e};

// Its pictures. Every open editor shares them.
struct Space {
  Space();
  juce::Image planet;
  look::Backdrop nebula;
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
// "attack", "decay", "sustain" and "release". `moons` must outlive it.
std::unique_ptr<juce::Component> CreateSpaceScene(juce::AudioProcessorValueTreeState& state,
                                                  const Moons& moons);

}  // namespace audio

#endif
