#ifndef DOMAINS_MEDIA_APPS_STUDIO_ABOUT_H
#define DOMAINS_MEDIA_APPS_STUDIO_ABOUT_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

#include "domains/media/apps/studio/appearance.h"
#include "domains/media/apps/studio/library.h"
#include "domains/media/libs/audio/ui/about.h"
#include "domains/media/libs/audio/ui/backdrop.h"
#include "domains/media/libs/audio/ui/licenses.h"
#include "domains/media/libs/engine/devices.h"

namespace studio {

// What to send with a problem: the version, the computer, the sound and the plug-ins. Not where
// anything is, as that often has the player's name in it.
juce::String Details(const engine::Devices& devices, const Finds& finds, bool looking);

// Studio's own, for its icon too.
void DrawMark(juce::Graphics& g, juce::Rectangle<int> area);

// As in every plug-in of ours, with the details to copy.
class AboutPage final : public juce::Component, private juce::Timer {
 public:
  static constexpr int kWidth = 120 * audio::look::kGrid, kHeight = 76 * audio::look::kGrid;

  // `details` are as they are whenever it is called. `closed` is for when the player is done with
  // it. It may delete this only later.
  AboutPage(std::function<juce::String()> details, std::function<void()> closed);
  ~AboutPage() override;

  std::function<void(const juce::URL&)> browse = [](const auto& url) {
    url.launchInDefaultBrowser();
  };
  std::function<void(const juce::String&)> copy = [](const auto& text) {
    juce::SystemClipboard::copyTextToClipboard(text);
  };

 private:
  void ShowLicenses();
  void timerCallback() override;

  const std::function<juce::String()> details_;
  juce::String shown_;

  audio::look::Backdrop backdrop_{TheTheme()};
  audio::look::LookAndFeel look_{backdrop_.theme()};
  audio::About about_;
  audio::Licenses licenses_;
};

}  // namespace studio

#endif
