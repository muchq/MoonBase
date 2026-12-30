# MuchQ Studio

A synth, ready to play, in a song that is never lost. What it becomes is in
[the plan](../../docs/WORKSTATION.md). It has no release yet.

```bash
bazel run //domains/media/apps/studio:MuchQ-Studio
```

- **`session`**: the song, undo, and the [engine](../../libs/engine) that plays it. `Edit` is the way
  to change a song.
- **`files`**: the File menu, and what it asks before it lets go of work.
- **`desk`**: what the window shows.
- **`main`**: the app, which starts itself again as the engine and as the scanner.

It keeps its settings, and a song that was never saved, in `~/.config/MuchQ/Studio` on Linux and in
`~/Library/Application Support/MuchQ/Studio` on a Mac. A song is a folder that ends in `.mqstudio`.
