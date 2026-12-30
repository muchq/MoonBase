#include "domains/media/apps/studio/files.h"

#include "domains/media/libs/project/project.h"

namespace studio {

void Files::Tell(const juce::String& what) {
  dialogs_.Ask(what, {"OK"}, 0, [this](int) { End(); });
}

void Files::Start(const juce::File& last) {
  if (!Begin()) return;
  const auto offer_last = [this, last] {
    if (last != juce::File() && project::HasAutosave(last)) return Offer(last, [this] { End(); });
    End();
  };
  if (project::HasAutosave(session_.place())) return Offer(session_.place(), offer_last);
  offer_last();
}

void Files::Offer(const juce::File& folder, Then then) {
  dialogs_.Ask("MuchQ Studio closed before " + folder.getFileNameWithoutExtension() +
                   " was saved. It kept the work.",
               {"Delete it", "Open it"}, 1, [this, folder, then = std::move(then)](int button) {
                 if (button == 0) {
                   project::DropAutosave(folder);
                   return then();
                 }
                 const auto opened = session_.Recover(folder);
                 if (opened.failed()) return Tell(opened.getErrorMessage());
                 End();
               });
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
  Finish([this] {
    dialogs_.ChooseToOpen([this](const juce::File& folder) {
      if (folder == juce::File()) return End();
      OpenIn(folder);
    });
  });
}

void Files::OpenIn(const juce::File& folder) {
  const auto open = [this, folder] {
    const auto opened = session_.Open(folder);
    if (opened.failed()) return Tell(opened.getErrorMessage());
    End();
  };
  // What is kept of the song that is open is what the player has just let go of.
  const bool from_before = folder != session_.place() || !session_.changed();
  if (from_before && project::HasAutosave(folder)) return Offer(folder, open);
  open();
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
  dialogs_.ChooseToSave(session_.name(), [this, then = std::move(then)](const juce::File& chosen) {
    if (chosen == juce::File()) return End();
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

}  // namespace studio
