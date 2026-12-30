#ifndef DOMAINS_MEDIA_APPS_STUDIO_FILES_H
#define DOMAINS_MEDIA_APPS_STUDIO_FILES_H

#include <juce_core/juce_core.h>

#include <functional>
#include <utility>

#include "domains/media/apps/studio/session.h"

namespace studio {

// How the player is asked. Each answer comes later.
class Dialogs {
 public:
  virtual ~Dialogs() = default;
  // Answers with the index of a button. `enter` is the one that Return presses. Closing it is the
  // last. Both have to be harmless.
  virtual void Ask(const juce::String& question, const juce::StringArray& buttons, int enter,
                   std::function<void(int)> answer) = 0;
  // Answers with a folder, or with File() if the player chose none.
  virtual void ChooseToOpen(std::function<void(juce::File)> answer) = 0;
  virtual void ChooseToSave(const juce::String& name, std::function<void(juce::File)> answer) = 0;
};

// The File menu. No work is lost here unless the player says so.
class Files final {
 public:
  // Both must outlive this.
  Files(Session& session, Dialogs& dialogs) : session_(session), dialogs_(dialogs) {}

  // As the app starts: offers what it kept when it was last open. `last` is the song that was.
  void Start(const juce::File& last);

  // Each does nothing while another waits for an answer.
  void New();
  void Open();
  void Save();
  void SaveAs();
  void Quit(std::function<void()> quit);

 private:
  using Then = std::function<void()>;

  bool Begin() { return !std::exchange(busy_, true); }
  void End() { busy_ = false; }
  void Tell(const juce::String& what);

  // Calls `then` once there is nothing left to save or the player doesn't want it.
  void Finish(Then then);
  void SaveThen(Then then);
  void SaveAsThen(Then then);
  void SaveIn(const juce::File& folder, Then then);
  void OpenIn(const juce::File& folder);
  // The work kept in `folder`. If it isn't wanted, `then`.
  void Offer(const juce::File& folder, Then then);

  Session& session_;
  Dialogs& dialogs_;
  bool busy_ = false;
};

}  // namespace studio

#endif
