# Project

What the [music workstation](../../docs/WORKSTATION.md) saves: a folder with a `project.json` in it.

- **It is only data.** Nothing here loads a plug-in, so a project opens the same with none of its
  plug-ins installed, and outlives the process they run in.
- **A plug-in is known by its format and ID**, never by where it is, so a project opens on another
  computer. `Missing` names the ones that aren't installed. Their settings stay in the project.
- **Saving never leaves half a file.** A save is written beside the project as `autosave.json`, then
  moved over `project.json` in one step.
- **`autosave.json` is there only if there is work that wasn't saved.** An app offers it on opening,
  and decides how often to write it.

## Changing the format

Raise `kVersion` in `project.cc` for any change to what is in the file, and keep reading the older
ones. An app refuses a newer version, as saving it again would lose what it couldn't read.
`testdata/first` was saved by version 1 and has to open for good.
