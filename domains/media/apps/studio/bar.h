#ifndef DOMAINS_MEDIA_APPS_STUDIO_BAR_H
#define DOMAINS_MEDIA_APPS_STUDIO_BAR_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

#include "domains/media/apps/studio/session.h"
#include "domains/media/apps/studio/transport.h"
#include "domains/media/libs/audio/ui/controls.h"
#include "domains/media/libs/audio/ui/look.h"

namespace studio {

// What is about the whole song and all of Studio, so it is the same whichever track is chosen: how
// fast, in what time, where the song is, its loop, what plays it, and how the computer copes.
class Bar final : public juce::Component {
 public:
  // Both must outlive this.
  Bar(Session& session, Transport& transport);
  ~Bar() override;

  // After a change in either.
  void Refresh();
  void Tick();  // Shows where the song is, and how the engine does.

  // Its bar and beat, or the beats left of the count.
  const juce::String& place() const { return place_; }
  // The same in minutes and seconds.
  const juce::String& time() const { return time_; }
  juce::Label& tempo();
  juce::PopupMenu Meters();
  // The player taps a beat, at this time in milliseconds.
  void Tap(double at);

  static constexpr int kPixelsPerBeat = 8;  // To drag the loop by.

  // What is wrong with all of Studio, or how much of its time the sound takes.
  const juce::String& status() const { return status_; }
  // The player clicks that, and nothing has to be restarted.
  std::function<void()> on_settings = [] {};
  // Whether anything has just come from a MIDI keyboard.
  bool midi() const { return midi_ > 0; }
  // 0 to 1 along the meter.
  void ShowLevel(float level);

  // Whether the computer's keys play notes. The player switches that, and is told of here.
  std::function<void(bool)> on_types = [](bool) {};
  void SetTypes(bool on);

 private:
  class Field;
  class Light;
  class Status;

  std::unique_ptr<Field> TempoField();
  std::unique_ptr<Field> LoopStart();
  std::unique_ptr<Field> LoopLength();
  double BeatsPerMinute() const;  // Where the song begins.
  void SetTempo(double to, int group);
  // The one that there is, or that there would be.
  engine::Loop Loop() const;
  void SetLoop(const juce::String& what, engine::Loop to, int group);
  void ShowStatus();
  void ShowPlace();
  void paint(juce::Graphics& g) override;
  void resized() override;

  Session& session_;
  Transport& transport_;
  juce::String place_, time_, meter_text_, status_;  // As shown.
  bool red_ = false;
  float load_ = 0;
  int late_ = 0;  // For how much longer it says that the disk was.
  audio::Key tap_, meter_, click_, count_, start_, play_, stop_, record_, loop_, types_;
  std::unique_ptr<Field> tempo_, loop_start_, loop_length_;
  std::unique_ptr<Light> light_;
  std::unique_ptr<Status> state_;
  std::vector<double> taps_;
  int taps_group_ = 0;
  int ticks_ = 0;
  int midi_ = 0;  // The ticks that the light stays on for.
  juce::Rectangle<int> where_;
};

}  // namespace studio

#endif
