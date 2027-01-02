#ifndef DOMAINS_MEDIA_APPS_STUDIO_FILES_H
#define DOMAINS_MEDIA_APPS_STUDIO_FILES_H

#include <juce_core/juce_core.h>

#include <functional>
#include <memory>
#include <utility>
#include <vector>

#include "domains/media/apps/studio/part.h"
#include "domains/media/apps/studio/session.h"
#include "domains/media/libs/engine/exporter.h"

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
  virtual void ChooseToOpen(const juce::String& title, const juce::File& start,
                            std::function<void(juce::File)> answer) = 0;
  // Answers with any number of sound files.
  virtual void ChooseSounds(const juce::File& start,
                            std::function<void(std::vector<juce::File>)> answer) = 0;
  virtual void ChooseToSave(const juce::String& title, const juce::File& suggested,
                            std::function<void(juce::File)> answer) = 0;
  // Shows how far something is, up to 1, until EndProgress. `cancel` is if the player wants no more
  // of it.
  virtual void ShowProgress(const juce::String& what, double& progress,
                            std::function<void()> cancel) = 0;
  virtual void EndProgress() = 0;
};

// As Place, for the song that is open, and at the rate that it plays.
Order Place(Session& session, Part part, const juce::File& where, engine::Loop selection = {});

// The File menu. No work is lost here unless the player says so.
class Files final {
 public:
  // Both must outlive this.
  Files(Session& session, Dialogs& dialogs);
  ~Files();

  // As the app starts: offers what it kept when it was last open. `last` is the song that was.
  void Start(const juce::File& last);

  // Each does nothing while another waits for an answer.
  void New();
  void Open();
  void Save();
  void SaveAs();
  // As Open, without asking which.
  void OpenRecent(const juce::File& folder);
  // The last that were opened or saved, newest first.
  static constexpr size_t kMostRecent = 10;
  const std::vector<juce::File>& recent() const { return recent_; }
  void SetRecent(std::vector<juce::File> songs);
  // After a change in those.
  std::function<void()> on_recent = [] {};
  // Writes sound files, with the instruments as they are now.
  void Export(Part part, engine::Loop selection = {});
  // Makes audio of what is in the song, to take its place there.
  void Bounce(const studio::Bounce& bounce);
  // Puts sound files that the player chooses at `at`, on the chosen track if it has audio.
  void Import(engine::Tick at);
  void Quit(std::function<void()> quit);

  // As Exporter's, if it is at it. It does that by itself.
  void Tick() {
    if (exporter_ != nullptr) exporter_->Tick();
  }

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
  void OpenFrom(const juce::File& folder);
  void Note(const juce::File& folder);  // As the most recent.
  // Asks whether to open the work kept in `folder` or to delete it.
  void Offer(const juce::File& folder, std::function<void(bool open)> answer);
  // Opens it. If it can't be, it stays where nothing is written over it.
  void Recover(const juce::File& folder);

  void ExportTo(Part part, const juce::File& where, engine::Loop selection);
  // Renders it, and then calls `then`. If it lacks anything, the player is asked first. `verb` and
  // `doing` are what this does, as in "Export" and "Exporting". `nothing` is why there may be
  // nothing to render though it all can play.
  struct Words {
    juce::String verb, doing, nothing = {};
  };
  using Rendered = std::function<void(float peak)>;
  void Render(Order order, const Words& words, const juce::String& name, Rendered then);
  void Write(engine::Job job, const Words& words, const juce::String& name, Rendered then);

  Session& session_;
  Dialogs& dialogs_;
  bool busy_ = false;
  std::vector<juce::File> recent_;
  juce::File exports_;  // Where the last one went, if any has.
  juce::File sounds_;   // Where the last that were imported are.
  std::unique_ptr<engine::Exporter> exporter_;
  // Where the last song was found or put.
  juce::File last_ = juce::File::getSpecialLocation(juce::File::userMusicDirectory);
};

}  // namespace studio

#endif
