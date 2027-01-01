# MuchQ Studio

![Three tracks and two buses, with effects on them and on the mix, and curves under two of the tracks](docs/studio.png)

Synths on tracks, to record and loop, in a song that is never lost. What it becomes is in
[the plan](../../docs/WORKSTATION.md). It has no release yet.

```bash
bazel run //domains/media/apps/studio:MuchQ-Studio
```

- **`session`**: the song, undo, and the [engine](../../libs/engine) that plays it. `Edit` is the way
  to change a song.
- **`files`**: the File menu, and what it asks before it lets go of work.
- **`part`**: what an export writes, of the song, its loop, a selection or each track. It needs only
  the song and its plug-ins, not the app.
- **`render`**: `MuchQ-Studio render song.mqstudio -o out.wav`, which writes the samples that the app
  exports at 48 kHz of the song as it was saved, with no screen or sound card. It says what went
  wrong, and its exit code is then not 0. The first time takes longer, as it opens every plug-in.
- **`transport`**: plays the song, and records onto it with **`take`**, which makes clips of what is
  played.
- **`effects`**: the row of a track's effects, or of the mix's. Each has a menu that opens its editor,
  bypasses, moves or removes it, and chooses what its sidechain hears.
- **`routes`**: the menu of where a track goes, the mix or a bus, and what it sends to other buses. Or
  what it moves, if it does that instead, and whose notes it has.
- **`target`**: what a curve, or an output of another track's plug-in, can move, in words and menus.
- **`desk`**: what the window shows. The tracks and their clips are **`arrangement`**, their names and
  mixer at the left are **`heads`**, and the row of keys above them is **`bar`**. A drag along the
  tracks selects time where there is no clip, and with Shift over a clip or the ruler too. On the
  ruler it draws the loop, moves it by its middle or stretches it by either end.
- **`lane`**: a curve of a track or of the whole mix: its volume, its pan, a parameter of a plug-in on
  it or the level of a send. The A beside its name opens it under the track. A click adds a point, on the beat unless Alt is down, a drag
  moves one, finely with Shift, and Delete removes the last one clicked.
- **`roll`**: the notes of one clip, to draw, move, stretch and quantize. A double-click on a clip
  opens it, and one where there is none makes a new clip.
- **`main`**: the app, which starts itself again as the engine, to export and as the scanner.

It keeps its settings, and a song that was never saved, in `~/.config/MuchQ/Studio` on Linux and in
`~/Library/Application Support/MuchQ/Studio` on a Mac. A song is a folder that ends in `.mqstudio`.
