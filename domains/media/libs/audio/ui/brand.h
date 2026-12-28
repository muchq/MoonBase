#ifndef DOMAINS_MEDIA_LIBS_AUDIO_UI_BRAND_H
#define DOMAINS_MEDIA_LIBS_AUDIO_UI_BRAND_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <vector>

#include "domains/media/libs/audio/ui/controls.h"
#include "domains/media/libs/audio/ui/look.h"
#include "domains/media/libs/audio/ui/preset_bar.h"

namespace audio {

// Part of a mark, in fractions of its side.
struct Moon {
  juce::Point<float> centre;
  float radius;
  float lit;  // From the upper left: 0 is a new moon, and 1 a full one.
};
Sketch Phases(std::vector<Moon> moons);

inline constexpr Moon kCrescent{{0.5f, 0.5f}, 0.46f, 0.35f};

// Which plug-in this is and who made it, beside its mark. A label, not a button.
class Brand final : public juce::Component {
 public:
  static constexpr int kHeight = PresetBar::kHeight;  // They share a row.
  static constexpr const char* kMaker = "muchq";

  Brand(const juce::String& name, Sketch mark);

  // Where each part goes.
  static juce::Rectangle<int> Mark();
  juce::Rectangle<int> Name() const;
  juce::Rectangle<int> Maker() const;
  // The maker's colour. It is less than the name's, but reads with no card behind it.
  static juce::Colour Quiet(const look::Theme& theme) {
    return theme.muted.interpolatedWith(theme.ink, 0.5f);
  }

  std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override {
    return std::make_unique<juce::AccessibilityHandler>(*this, juce::AccessibilityRole::staticText);
  }

 private:
  void paint(juce::Graphics& g) override;

  const juce::String name_;
  const Sketch mark_;
};

}  // namespace audio

#endif
