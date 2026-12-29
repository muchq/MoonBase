#ifndef DOMAINS_MEDIA_APPS_HOPSCOTCH_SCENE_H
#define DOMAINS_MEDIA_APPS_HOPSCOTCH_SCENE_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <optional>
#include <vector>

#include "domains/media/apps/hopscotch/chalk.h"
#include "domains/media/apps/hopscotch/parameters.h"
#include "domains/media/libs/audio/dsp/most.h"
#include "domains/media/libs/audio/dsp/song.h"
#include "domains/media/libs/audio/ui/backdrop.h"
#include "domains/media/libs/audio/ui/draggable.h"

namespace hopscotch {

// What came in since it was last looked at, and the song's tempo. One thread adds and
// another takes. Any may ask about the song.
class Meter {
 public:
  void Add(float peak, const audio::Song& song);
  // The loudest, or nothing if nothing was added.
  std::optional<float> Take();
  // Without its position.
  audio::Song song() const { return {.bpm = bpm_, .bar = bar_, .position = {}}; }

 private:
  audio::Most peak_;
  std::atomic<bool> added_{false};
  std::atomic<double> bpm_{audio::Song{}.bpm}, bar_{audio::Song{}.bar};
};

// A game of hopscotch on tarmac. Time goes from left to right, closer together the longer it
// is. Each repeat has a square where it lands, smaller the quieter it is, and a stone hops from
// one to the next. What came in blows across as dust, and each square lights up as it passes.
//
// Dragging the first square across sets the time, or with a song to keep to, the note. The
// stone sets the feedback by how high its second hop is.
class Scene final : public audio::Draggable, private juce::Timer {
 public:
  // All of these must outlive it.
  Scene(juce::AudioProcessorValueTreeState& state, Meter& meter, audio::look::Backdrop& backdrop);

  // Takes what came in and moves on by a frame.
  void timerCallback() override;

  struct Square {
    juce::Rectangle<float> area;
    float seconds;  // After the sound itself.
    float level;    // As a gain, next to the first.
  };
  // Those with room to be seen.
  std::vector<Square> Squares() const;
  juce::Rectangle<float> Stone() const;
  // Where a time is, and the other way.
  float Across(float seconds) const;
  float SecondsAt(float x) const;

  // The words underneath.
  juce::String Every() const;
  juce::String Fades() const;
  static juce::Font Letters() { return audio::look::Type(); }

 private:
  static constexpr int kFramesPerSecond = 30;
  static constexpr int kFrames = kFramesPerSecond * 4 + 1;

  audio::DelaySettings Settings() const { return reader_.Read(song_); }
  float Ground() const;
  // How loud it was that long ago, 0..1 over the range that shows.
  float Loudness(float seconds, float gain) const;
  float Note(float start, float right) const;
  Handle* Under(juce::Point<float> at) override;

  void paint(juce::Graphics& g) override;
  void DrawScale(juce::Graphics& g) const;
  void DrawDust(juce::Graphics& g) const;
  void DrawHops(juce::Graphics& g, const std::vector<Square>& squares) const;
  void DrawSquares(juce::Graphics& g, const std::vector<Square>& squares) const;

  const SettingsReader reader_;
  Meter& meter_;
  audio::look::Backdrop& backdrop_;
  const juce::SharedResourcePointer<Box> box_;
  Handle &note_, &time_, &feedback_;
  juce::ParameterAttachment ping_pong_;

  audio::Song song_;
  int frame_ = 0;
  float last_ = 0.0f;
  int waited_ = 0;                     // Frames since that was new.
  std::array<float, kFrames> past_{};  // What came in, the newest first.
};

}  // namespace hopscotch

#endif
