# Project

What the [music workstation](../../docs/WORKSTATION.md) saves: a folder with a `project.json` in it.

- **It is only data.** Nothing here loads a plug-in, so a project opens the same with none of its
  plug-ins installed, and outlives the process they run in.
- **A plug-in is known by its format and ID**, never by where it is, so a project opens on another
  computer. `Find` says whether it is installed. If not, its settings stay in the project.
- **A track has clips, and places on the timeline that play them.** A clip can be in several places or
  none. A place longer than its clip repeats it, and one can begin partway through, so trimming loses
  no notes. `NotesOf` lists what a track plays.
- **A note is a line of the file**: `start length key velocity`, in ticks from the start of its clip.
- **A track keeps its ID**, so an app can undo and autosave without mixing two up.
- **A plug-in's settings are a file in `settings/`**, written once and shared by every save that has
  them, so an autosave writes the notes and only the settings that changed. They go once no project
  in the folder names them.
- **A sound file is copied into `audio/`**, under its own name and a few random letters. So no name
  ever means another sound, even if its file has gone. They stay there once no clip has them.
- **Copying a `Project` is cheap**, as copies share their notes and settings. That is an undo step.
- **Saving never leaves half a file.** A save is written beside the project as `autosave.json`, then
  moved over `project.json` in one step.
- **`autosave.json` is there only if there is work that wasn't saved.** An app offers it on opening,
  and decides how often to write it.

## Changing the format

Raise `kVersion` in `project.cc` for any change to what is in the file, and keep reading the older
ones. An app refuses a newer version, as saving it again would lose what it couldn't read.
`testdata/first` to `ninth` were saved by versions 1 to 9, and have to open for good.

- **1**: tracks, each with an instrument and its settings.
- **2**: clips, places, tempo, time signatures, a loop, track IDs, and settings in files of their own. A
  clip has room for pitch bend and other controllers, which nothing plays yet.
- **3**: the volume, pan and mute of each track. Solo isn't saved, as it is for listening.
- **4**: the effects of each track and of the mix.
- **5**: buses, what goes to them, and what each sidechain hears.
- **6**: the curves of each track and plug-in.
- **7**: tracks that move others, which notes they follow, and what moves each thing.
- **8**: the volume, pan and curves of the mix, and the curve of each send.
- **9**: audio tracks, whose clips are sound files, and where each place begins, ends and goes round.
