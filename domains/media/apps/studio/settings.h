#ifndef DOMAINS_MEDIA_APPS_STUDIO_SETTINGS_H
#define DOMAINS_MEDIA_APPS_STUDIO_SETTINGS_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

#include "domains/media/apps/studio/appearance.h"
#include "domains/media/apps/studio/files.h"
#include "domains/media/apps/studio/library.h"
#include "domains/media/apps/studio/session.h"
#include "domains/media/libs/audio/ui/backdrop.h"
#include "domains/media/libs/audio/ui/controls.h"

namespace studio {

// What is the same for every song: the sound, the keyboards, and the plug-ins with the
// folders they are in. Each choice counts at once.
class Settings final : public juce::Component, private juce::ListBoxModel, private juce::Timer {
 public:
  static constexpr int kWidth = 120 * audio::look::kGrid, kHeight = 76 * audio::look::kGrid;

  // All must outlive this.
  Settings(Session& session, Library& library, Dialogs& dialogs, Appearance& appearance);
  ~Settings() override;

  // After a change in either, and by itself while it is open.
  void Refresh();

  juce::PopupMenu Outputs();
  juce::PopupMenu Buffers();
  juce::PopupMenu Keyboards();
  juce::PopupMenu Appearances();

  // Of the list of plug-ins. What there is to do with one is on a key at its end.
  struct Row {
    juce::String text, detail = {}, key = {};
    std::function<void()> act = {};
    bool heading = false, faint = false;
  };
  const std::vector<Row>& rows() const { return rows_; }

 private:
  class Line;
  // The name of a choice, over the key that has it.
  struct Choice {
    Choice(const char* id, const char* title, std::function<juce::PopupMenu()> menu);
    juce::String text;
    juce::Rectangle<int> name;
    audio::Key key;
  };

  std::vector<Row> Rows();
  void AddFolder();
  // Does what its key does, by number, once what called this is over: it may replace the key.
  void Act(int row);

  int getNumRows() override { return static_cast<int>(rows_.size()); }
  void paintListBoxItem(int, juce::Graphics&, int, int, bool) override {}
  juce::Component* refreshComponentForRow(int row, bool, juce::Component* there) override;
  void timerCallback() override { Refresh(); }
  void paint(juce::Graphics& g) override;
  void resized() override;

  Session& session_;
  Library& library_;
  Dialogs& dialogs_;
  Appearance& appearance_;
  audio::look::Backdrop backdrop_{TheTheme()};
  audio::look::Panel panel_{backdrop_, *this};
  audio::look::LookAndFeel look_{backdrop_.theme()};
  Choice output_, buffer_, keyboards_, looks_;
  std::vector<Row> rows_;
  juce::ListBox list_{"Plug-ins", this};
  juce::Rectangle<int> left_, right_;
};

}  // namespace studio

#endif
