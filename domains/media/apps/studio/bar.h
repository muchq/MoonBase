#ifndef DOMAINS_MEDIA_APPS_STUDIO_BAR_H
#define DOMAINS_MEDIA_APPS_STUDIO_BAR_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>

#include "domains/media/apps/studio/session.h"
#include "domains/media/apps/studio/transport.h"
#include "domains/media/libs/audio/ui/controls.h"
#include "domains/media/libs/audio/ui/look.h"

namespace studio {

// Plays and records, and says where the song is, how fast, and in what time.
class Bar final : public juce::Component {
 public:
  // Both must outlive this.
  Bar(Session& session, Transport& transport);
  ~Bar() override;

  // After a change in either.
  void Refresh();
  void Tick();  // Shows where the song is.

  // Its bar and beat, or the beats left of the count.
  const juce::String& place() const { return place_; }
  juce::Label& tempo();
  juce::PopupMenu Meters();

 private:
  class Tempo;

  double BeatsPerMinute() const;           // Where the song begins.
  void SetTempo(double to, int drag = 0);  // All of a drag, by its number, is one edit.
  void paint(juce::Graphics& g) override;
  void resized() override;

  Session& session_;
  Transport& transport_;
  juce::String place_, time_;  // As shown.
  audio::Key start_, play_, record_, loop_, click_, count_, meter_;
  std::unique_ptr<Tempo> tempo_;
  juce::Rectangle<int> where_, bpm_;
};

}  // namespace studio

#endif
