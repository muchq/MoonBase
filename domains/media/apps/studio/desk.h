#ifndef DOMAINS_MEDIA_APPS_STUDIO_DESK_H
#define DOMAINS_MEDIA_APPS_STUDIO_DESK_H

#include <juce_audio_utils/juce_audio_utils.h>

#include <algorithm>
#include <functional>

#include "domains/media/apps/studio/appearance.h"
#include "domains/media/apps/studio/arrangement.h"
#include "domains/media/apps/studio/bar.h"
#include "domains/media/apps/studio/footer.h"
#include "domains/media/apps/studio/meter.h"
#include "domains/media/apps/studio/session.h"
#include "domains/media/apps/studio/transport.h"
#include "domains/media/libs/audio/app/keys.h"
#include "domains/media/libs/audio/ui/backdrop.h"
#include "domains/media/libs/audio/ui/controls.h"

namespace studio {

// What the window shows: what is about all of the song, the song, and keys to play the chosen
// track.
class Desk final : public juce::Component,
                   private juce::MidiKeyboardState::Listener,
                   private juce::ComponentListener,
                   private juce::Timer {
 public:
  static constexpr int kWidth = 120 * audio::look::kGrid;
  static constexpr int kTop = 5 * audio::look::kGrid;
  static constexpr int kKeys = 9 * audio::look::kGrid;
  // At first, and the least that everything has room in. More is for the song.
  static constexpr int kSong = 57 * audio::look::kGrid + Footer::kHeight;

  // Both must outlive this.
  Desk(Session& session, Transport& transport);
  ~Desk() override;

  audio::Keys& keys() { return keys_; }
  const audio::look::Theme& theme() const { return backdrop_.theme(); }

  Bar& bar() { return bar_; }
  Arrangement& arrangement() { return arrangement_; }
  Footer& footer() { return footer_; }

  // The player asks for the settings.
  std::function<void()> on_settings = [] {};
  // Whether the computer's keys play notes, and that the player has switched that.
  void SetTypes(bool on);
  std::function<void(bool)> on_types = [](bool) {};

  // Whether the piano is there to click, unless the notes are open, and that the player has
  // switched that.
  void ShowPiano(bool on);
  bool piano() const { return piano_; }
  std::function<void(bool)> on_piano = [](bool) {};

  // After a change in either.
  void Refresh();

  // Of all of the song, from 0 to 1.
  float level() const {
    return std::min(1.0f - arrangement_.heads().level(engine::kMix) / Meter::kQuietest, 1.0f);
  }
  void Tick();

 private:
  void handleNoteOn(juce::MidiKeyboardState*, int channel, int note, float velocity) override;
  void handleNoteOff(juce::MidiKeyboardState*, int channel, int note, float velocity) override;
  // What is held in the window of a plug-in, which plays as if it were typed here.
  void HoldElsewhere(const juce::String& held);
  void timerCallback() override { Tick(); }
  // The piano roll has a piano of its own.
  void componentVisibilityChanged(juce::Component&) override { PlacePiano(); }
  void PlacePiano();
  void paint(juce::Graphics& g) override;
  void resized() override;

  Session& session_;
  Transport& transport_;
  audio::look::Backdrop backdrop_{TheTheme()};
  audio::look::LookAndFeel look_{backdrop_.theme()};
  juce::MidiKeyboardState held_;
  Bar bar_;
  Arrangement arrangement_;
  Footer footer_;
  audio::Keys keys_;
  bool piano_ = false;
  juce::String elsewhere_;
  juce::TooltipWindow tips_{this};
};

}  // namespace studio

#endif
