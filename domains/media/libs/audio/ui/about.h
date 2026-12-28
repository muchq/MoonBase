#ifndef DOMAINS_MEDIA_LIBS_AUDIO_UI_ABOUT_H
#define DOMAINS_MEDIA_LIBS_AUDIO_UI_ABOUT_H

#include <juce_audio_processors/juce_audio_processors.h>

// What a plug-in says about itself, to read in a Sheet.
namespace audio {

inline constexpr const char* kSource = "https://github.com/muchq/MoonBase";

// Its name, version and format, and what changed in each version.
juce::String AboutText(const juce::AudioProcessor& plugin);

// Everything in it, then the terms of each.
juce::String LicensesText();

}  // namespace audio

#endif
