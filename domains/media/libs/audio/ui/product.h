#ifndef DOMAINS_MEDIA_LIBS_AUDIO_UI_PRODUCT_H
#define DOMAINS_MEDIA_LIBS_AUDIO_UI_PRODUCT_H

#include <juce_core/juce_core.h>

#include <vector>

namespace audio {

struct Product {
  juce::String version;
  juce::String changes;  // Its CHANGELOG.md.
};
// The plug-in this is linked into. Each has a definition of its own from plugin.bzl, as each has
// one of createPluginFilter.
Product ThisProduct();

// Something compiled in, and the terms it comes under.
struct Notice {
  juce::String name;
  juce::String version;
  juce::String license;
  juce::String text;
};
// What everything with this look has compiled in, `ours` first.
std::vector<Notice> Notices(const juce::String& ours = "This plug-in");

}  // namespace audio

#endif
