#ifndef DOMAINS_MEDIA_LIBS_AUDIO_UI_POSTER_H
#define DOMAINS_MEDIA_LIBS_AUDIO_UI_POSTER_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace audio {

// When a poster is drawn.
struct Moment {
  static constexpr float kLongAgo = 1000.0f;

  float seconds = 0.0f;       // Since it was opened.
  float poked = kLongAgo;     // Since it was last clicked.
  int pokes = 0;              // How often it was.
  juce::Point<float> lean{};  // Where the mouse is from the middle, -1..1 each way.
};

// What a plug-in has on its About: a line of its own, and a moving picture for the right of the
// window, over what its Backdrop has there.
struct Poster {
  // Any thread may call it, one at a time, so it can't use a font or a component.
  using Draw = std::function<void(juce::Graphics&, juce::Rectangle<float>, const Moment&)>;

  juce::String line;
  Draw draw;
};

// For one that brings none: its mark, floating, which a click swings.
Poster MarkPoster(std::function<void(juce::Graphics&, juce::Rectangle<int>)> mark,
                  juce::Colour colour, juce::String line = {});

// The square that a poster's subject goes in, clear of the words.
juce::Rectangle<float> Stage(juce::Rectangle<float> window);

// From 0 to 1 over the first `length` seconds, slowing down.
float Arrive(float seconds, float length);
// A swing that dies away: 1 at first.
float Ring(float seconds, float hz, float decay_s);

// Twinkling, and nearer ones moving more with the mouse.
void DrawStars(juce::Graphics& g, juce::Rectangle<float> area, const Moment& moment,
               juce::Colour colour);

// A soft light round a point.
void DrawHalo(juce::Graphics& g, juce::Point<float> centre, float radius, juce::Colour colour);

// A halo that moves and dims but keeps its size and colour, kept because a large one is slow to
// make.
class Halo {
 public:
  void Draw(juce::Graphics& g, juce::Point<float> centre, float radius, juce::Colour colour,
            float bright = 1.0f);

 private:
  juce::Image picture_;
};

// This wide, and slow to make, so keep it. `lit` is as a Moon has it: see brand.h.
juce::Image MoonPicture(int size, juce::Colour pale, juce::Colour dark, float lit);

}  // namespace audio

#endif
