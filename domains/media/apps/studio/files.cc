#include "domains/media/apps/studio/files.h"

#include "domains/media/apps/studio/part.h"
#include "domains/media/libs/project/project.h"

namespace studio {
namespace {

// Of tracks and effects.
juce::String Names(const project::Project& song, const std::vector<int>& ids) {
  juce::StringArray names;
  for (const int id : ids) {
    const auto* const track = project::Find(song, id);
    names.add(track ? track->name : project::PluginOf(song, id)->name);
  }
  return names.joinIntoString(", ");
}

}  // namespace

Order Place(Session& session, Part part, const juce::File& where, engine::Loop selection) {
  auto& engine = session.engine();
  const auto look = [&](int plugin, const project::Plugin&) -> Found {
    using State = engine::Engine::State;
    const auto loaded = engine.tracks().find(plugin);
    if (loaded == engine.tracks().end()) return {};
    const auto& [id, now] = *loaded;
    if (now.state == State::kPlaying) return {.plugin = now.plugin};
    return {.loading = now.state == State::kLoading,
            .off = now.state == State::kCrashed || now.state == State::kHung};
  };
  const double rate = engine.devices().rate;
  return Place(session.song(), look, rate > 0 ? rate : engine::Job().rate, part, where, selection);
}

void Files::Tell(const juce::String& what) {
  dialogs_.Ask(what, {"OK"}, 0, [this](int) { End(); });
}

void Files::Start(const juce::File& last) {
  if (!Begin()) return;
  const auto offer_last = [this, last] {
    if (last == juce::File() || !project::HasAutosave(last)) return End();
    Offer(last, [this, last](bool open) {
      if (open) return Recover(last);
      project::DropAutosave(last);
      End();
    });
  };
  const auto untitled = session_.place();
  if (!project::HasAutosave(untitled)) return offer_last();
  Offer(untitled, [this, untitled, offer_last](bool open) {
    if (open) return Recover(untitled);
    project::DropAutosave(untitled);
    offer_last();
  });
}

void Files::Offer(const juce::File& folder, std::function<void(bool)> answer) {
  dialogs_.Ask("MuchQ Studio closed before " + folder.getFileNameWithoutExtension() +
                   " was saved. It kept the work.",
               {"Delete it", "Open it"}, 1,
               [answer = std::move(answer)](int button) { answer(button == 1); });
}

void Files::Recover(const juce::File& folder) {
  const auto opened = session_.Recover(folder);
  if (opened.wasOk()) return End();
  // Out of the way only if this song's would go there. What is missing may come yet.
  const auto kept =
      folder == session_.place() ? project::SetAsideAutosave(folder) : project::AutosaveOf(folder);
  Tell(opened.getErrorMessage() + "\nIt is still in " + kept.getFullPathName());
}

void Files::New() {
  if (!Begin()) return;
  Finish([this] {
    session_.New();
    End();
  });
}

void Files::Open() {
  if (!Begin()) return;
  dialogs_.ChooseToOpen(last_, [this](const juce::File& folder) {
    if (folder == juce::File()) return End();
    last_ = folder.getParentDirectory();
    // What is kept of the song that is open is what the player lets go of now.
    const bool from_before = folder != session_.place() || !session_.changed();
    if (!from_before || !project::HasAutosave(folder))
      return Finish([this, folder] {
        const auto opened = session_.Open(folder);
        opened.wasOk() ? End() : Tell(opened.getErrorMessage());
      });
    Offer(folder, [this, folder](bool kept) {
      Finish([this, folder, kept] {
        if (kept) return Recover(folder);
        const auto opened = session_.Open(folder);
        if (opened.failed()) return Tell(opened.getErrorMessage());
        project::DropAutosave(folder);
        End();
      });
    });
  });
}

void Files::Save() {
  if (!Begin()) return;
  SaveThen([this] { End(); });
}

void Files::SaveAs() {
  if (!Begin()) return;
  SaveAsThen([this] { End(); });
}

void Files::Quit(std::function<void()> quit) {
  if (!Begin()) return;
  Finish([this, quit = std::move(quit)] {
    session_.Discard();
    End();
    quit();
  });
}

void Files::Finish(Then then) {
  // Only then is it known whether anything has changed.
  session_.Fetch([this, then = std::move(then)] {
    if (!session_.changed()) return then();
    dialogs_.Ask("Save the changes to " + session_.name() + "?", {"Save", "Don't save", "Cancel"},
                 0, [this, then](int button) {
                   if (button == 0) return SaveThen(then);
                   if (button == 1) return then();
                   End();
                 });
  });
}

void Files::SaveThen(Then then) {
  if (const auto& folder = session_.folder()) return SaveIn(*folder, std::move(then));
  SaveAsThen(std::move(then));
}

void Files::SaveAsThen(Then then) {
  // One that is there already would open, and the song would go inside it.
  dialogs_.ChooseToSave(
      "Save the song", last_.getNonexistentChildFile(session_.name(), kExtension),
      [this, then = std::move(then)](const juce::File& chosen) {
        if (chosen == juce::File()) return End();
        last_ = chosen.getParentDirectory();
        for (auto outer = last_; !outer.isRoot(); outer = outer.getParentDirectory()) {
          if (!outer.hasFileExtension(kExtension)) continue;
          last_ = outer.getParentDirectory();
          return Tell("That is inside another song, " + outer.getFileNameWithoutExtension() +
                      ". Choose another folder.");
        }
        const auto folder = chosen.hasFileExtension(kExtension)
                                ? chosen
                                : chosen.getSiblingFile(chosen.getFileName() + kExtension);
        if (!folder.exists() || folder == session_.folder()) return SaveIn(folder, then);
        dialogs_.Ask("There is already a " + folder.getFileNameWithoutExtension() + ". Replace it?",
                     {"Replace", "Cancel"}, 1, [this, folder, then](int button) {
                       if (button == 0) return SaveIn(folder, then);
                       End();
                     });
      });
}

void Files::SaveIn(const juce::File& folder, Then then) {
  session_.Save(folder, [this, then = std::move(then)](const juce::Result& saved) {
    if (saved.failed()) return Tell(saved.getErrorMessage());
    then();
  });
}

void Files::Export(Part part, engine::Loop selection) {
  if (!Has(session_.song(), part, selection) || !Begin()) return;
  const bool folder = part == Part::kEachTrack;
  const auto in = exports_ == juce::File() ? last_ : exports_;
  const auto [title, ending] = [part]() -> std::pair<const char*, const char*> {
    switch (part) {
      case Part::kSong:
        return {"Export the song", ".wav"};
      case Part::kLoop:
        return {"Export the loop", " loop.wav"};
      case Part::kSelection:
        return {"Export the selection", " selection.wav"};
      case Part::kEachTrack:
        return {"Export each track to a folder", " tracks"};
    }
    return {};
  }();
  const auto name = session_.name() + ending;
  dialogs_.ChooseToSave(
      title,
      // A folder that is there already would open, and the tracks would go inside it.
      folder ? in.getNonexistentChildFile(name, "") : in.getChildFile(name),
      [this, part, selection, folder](const juce::File& chosen) {
        if (chosen == juce::File()) return End();
        exports_ = chosen.getParentDirectory();
        const auto where = folder || chosen.hasFileExtension("wav")
                               ? chosen
                               : chosen.getSiblingFile(chosen.getFileName() + ".wav");
        if (!where.exists()) return ExportTo(part, where, selection);
        dialogs_.Ask(
            "There is already a " + where.getFileName() +
                (folder
                     ? ". Replace the tracks in it? Those that are muted or silent now lose their "
                       "files. Any other files there stay."
                     : ". Replace it?"),
            {"Replace", "Cancel"}, 1, [this, part, selection, where](int button) {
              button == 0 ? ExportTo(part, where, selection) : End();
            });
      });
}

void Files::ExportTo(Part part, const juce::File& where, engine::Loop selection) {
  session_.Fetch([this, part, selection, where] {
    auto [job, silent, loading, missing, stops] = Place(session_, part, where, selection);
    if (!loading.empty())
      return Tell("Still loading: " + Names(session_.song(), loading) +
                  ". Export again in a moment.");
    const auto cant = Names(session_.song(), silent) + " can't play";
    if (job.outputs.empty())
      return Tell("There is nothing to export, as " +
                  (AllMuted(session_.song()) ? juce::String("every track is muted.")
                   : stops          ? Names(session_.song(), {*stops}) + " on the mix is off."
                   : silent.empty() ? juce::String("no track is playing.")
                                    : cant + "."));
    const auto name = where.getFileNameWithoutExtension();
    juce::StringArray lacks;
    if (!silent.empty()) lacks.add(cant + " and will be left out.");
    if (!missing.empty())
      lacks.add(Names(session_.song(), missing) + " can't be loaded, so the sound will go past.");
    if (lacks.isEmpty()) return Render(std::move(job), name);
    dialogs_.Ask(lacks.joinIntoString(" ") + " Export anyway?", {"Export", "Cancel"}, 1,
                 [this, job = std::move(job), name](int button) {
                   button == 0 ? Render(job, name) : End();
                 });
  });
}

void Files::Render(engine::Job job, const juce::String& name) {
  exporter_ = std::make_unique<engine::Exporter>(session_.engine().program(), std::move(job),
                                                 [this](const auto& end) { Exported(end); });
  dialogs_.ShowProgress("Exporting " + name, exporter_->progress, [this] {
    dialogs_.EndProgress();
    exporter_.reset();
    End();
  });
}

void Files::Exported(const engine::Exporter::End& end) {
  dialogs_.EndProgress();
  exporter_.reset();
  if (end.how.failed()) return Tell("The export failed: " + end.how.getErrorMessage());
  const auto too_loud = TooLoud(end.peak);
  if (too_loud.isEmpty()) return End();
  Tell("It is exported, but it is " + too_loud +
       ", so most players will distort it. Turn the tracks down and export it "
       "again.");
}

}  // namespace studio
