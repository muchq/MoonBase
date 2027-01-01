#ifndef DOMAINS_MEDIA_APPS_STUDIO_DESK_H
#define DOMAINS_MEDIA_APPS_STUDIO_DESK_H

#include <juce_audio_utils/juce_audio_utils.h>

#include <algorithm>
#include <functional>

#include "domains/media/apps/studio/arrangement.h"
#include "domains/media/apps/studio/bar.h"
#include "domains/media/apps/studio/devices.h"
#include "domains/media/apps/studio/meter.h"
#include "domains/media/apps/studio/session.h"
#include "domains/media/apps/studio/transport.h"
#include "domains/media/libs/audio/app/keys.h"
#include "domains/media/libs/audio/ui/backdrop.h"
#include "domains/media/libs/audio/ui/controls.h"

namespace studio {

// What the window shows: what is about all of the song, the song, what the chosen track has, and
// keys to play that.
class Desk final : public juce::Component,
                   private juce::MidiKeyboardState::Listener,
                   private juce::Timer {
 public:
  static constexpr int kWidth = 120 * audio::look::kGrid;
  static constexpr int kTop = 10 * audio::look::kGrid;
  static constexpr int kDevices = Devices::kHeight + 4 * audio::look::kGrid;
  // At first, and the least that everything has room in. More is for the song.
  static constexpr int kSong = 47 * audio::look::kGrid;

  // Both must outlive this.
  Desk(Session& session, Transport& transport);
  ~Desk() override;

  audio::Keys& keys() { return keys_; }
  const audio::look::Theme& theme() const { return backdrop_.theme(); }

  Bar& bar() { return bar_; }
  Arrangement& arrangement() { return arrangement_; }
  Devices& devices() { return devices_; }

  // The player asks for the settings.
  std::function<void()> on_settings = [] {};
  // Whether the computer's keys play notes, and that the player has switched that.
  void SetTypes(bool on);
  std::function<void(bool)> on_types = [](bool) {};

  // After a change in either.
  void Refresh();

  // 0 to 1 along the meter.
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
  void paint(juce::Graphics& g) override;
  void resized() override;

  Session& session_;
  Transport& transport_;
  audio::look::Backdrop backdrop_{audio::look::kRust};
  audio::look::Panel panel_{backdrop_, *this};
  audio::look::LookAndFeel look_{backdrop_.theme()};
  juce::MidiKeyboardState held_;
  Bar bar_;
  Arrangement arrangement_;
  Devices devices_;
  audio::Keys keys_;
  juce::String elsewhere_;
  juce::TooltipWindow tips_{this};
  juce::Rectangle<int> top_, song_, card_;
};

}  // namespace studio

#endif
