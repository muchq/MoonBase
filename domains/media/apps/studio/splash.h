#ifndef DOMAINS_MEDIA_APPS_STUDIO_SPLASH_H
#define DOMAINS_MEDIA_APPS_STUDIO_SPLASH_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

#include "domains/media/apps/studio/appearance.h"
#include "domains/media/libs/audio/ui/backdrop.h"
#include "domains/media/libs/audio/ui/controls.h"
#include "domains/media/libs/audio/ui/look.h"
#include "domains/media/libs/engine/finder.h"

namespace studio {

// In place of the window the first time, while every plug-in there is has to be opened.
class Splash final : public juce::Component {
 public:
  static constexpr int kWidth = 52 * audio::look::kGrid, kHeight = 46 * audio::look::kGrid;

  // `on_go_on` is for its key, and for Return and Escape. It may be called more than once.
  explicit Splash(std::function<void()> on_go_on);
  ~Splash() override;

  void Show(const engine::Search& search);

  bool keyPressed(const juce::KeyPress& key) override;

 private:
  void paint(juce::Graphics& g) override;
  void resized() override;
  void userTriedToCloseWindow() override;  // Which quits.

  const std::function<void()> on_go_on_;
  audio::look::Backdrop backdrop_{TheTheme()};
  audio::look::Panel panel_{backdrop_, *this};
  audio::look::LookAndFeel look_{backdrop_.theme()};
  const juce::Image icon_;
  audio::Key go_on_;
  engine::Search search_;
};

}  // namespace studio

#endif
