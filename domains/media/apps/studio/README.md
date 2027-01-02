# MuchQ Studio

![A synth, three tracks of sound files and a bus: each has its effects under its name, beside its clips](docs/tracks.png)

Synths and samples on tracks, to record and loop, in a song that is never lost. What it becomes is in
[the plan](../../docs/WORKSTATION.md).

[Download MuchQ-Studio 0.16.0](https://github.com/muchq/MoonBase/releases/tag/studio-v0.16.0), a beta,
from under **Assets**:

- **On a Mac**, with macOS 26 or later on Apple silicon: unzip `MuchQ-Studio-0.16.0.zip`, move
  MuchQ-Studio to your Applications folder and open it.
- **On Linux**, for x86_64, from Ubuntu 22.04 or Debian 12 on: unpack
  `MuchQ-Studio-0.16.0-linux-x86_64.tar.gz` and run `MuchQ-Studio`. It needs X11 or XWayland, ALSA,
  FreeType and Fontconfig, which desktops already have, and Zenity or KDialog to open and save songs.

**On Linux:** [`muchq-plugins`](../installer_linux/README.md) puts it among your desktop's apps instead, and updates
it. If you unpacked Studio yourself before, delete that copy. Your songs and settings stay.

```sh
wget -nv -O - https://raw.githubusercontent.com/muchq/MoonBase/main/domains/media/apps/installer_linux/muchq-plugins | python3 -I - install studio
```

It comes with no instruments. It plays any VST3 you have, and [ours](https://muchq.com/audio). The
first time, it opens each of them to see what it is. You needn't wait: **Continue in Background**, and
each is in the menus once it is found. If you install one while it is open, choose **Rescan** in
Settings.
[What changed](CHANGELOG.md) is in **About** too, with a key that copies what to paste into
[a report of a problem](https://github.com/muchq/MoonBase/issues/new).

![A bass and its bounce on a new track right below it: the same sound as audio, and the old one muted](docs/bounce.png)

![The mixer under the arrangement: a strip for each, with its instrument, effects, sends, output, pan and fader](docs/mixer.png)

![The mixer at its full height](docs/mixer-full.png)

![In the light: Studio follows the system, or is always light or dark](docs/light.png)

![The piano roll, with the plug-ins of its track over it](docs/roll.png)

![The first time: how far it is with the plug-ins, and a key to go on without waiting](docs/splash.png)

To build it instead:

```bash
bazel run //domains/media/apps/studio:MuchQ-Studio
```

![Settings: the sound and the keyboards, beside the folders and the plug-ins in them](docs/settings.png)

- **`session`**: the song, undo, and the [engine](../../libs/engine) that plays it. `Edit` is the way
  to change a song.
- **`files`**: the File menu, with the last ten songs, and what it asks before it lets go of work.
  It makes bounces too.
- **`part`**: what an export writes, of the song, its loop, a selection or each track, and what a bounce
  does. It needs only the song and its plug-ins, not the app.
- **`render`**: `MuchQ-Studio render song.mqstudio -o out.wav`, which writes the samples that the app
  exports at 48 kHz of the song as it was saved, with no screen or sound card. It says what went
  wrong, and its exit code is then not 0. The first time takes longer, as it opens every plug-in.
- **`transport`**: plays the song, and records onto it with **`take`**, which makes clips of what is
  played.
- **`slots`**: a plug-in where it is used, on a track, on its strip and over the roll, and the menus
  there. A click opens its editor. Its arrow, or a right-click, opens its menu: to replace an
  instrument, or to bypass, move or remove an effect and choose what its sidechain hears. On a track
  all its effects are in one slot, which opens a menu of them.
- **`footer`**: under the song, how the chosen track is doing, and a key to restart a plug-in.
- **`mixer`**: a strip for each track that is heard, and for the main one: its instrument, its effects,
  a knob for each bus that it could send to, where it goes, pan, a fader with a meter and a
  scale, its peak since any was clicked or the song began, mute and solo. A double-click on a knob
  sends nothing. The key at the top left, or **View > Mixer**, opens it under the arrangement, with a
  divider to drag. The arrow beside that gives it the whole height.
- **`controls`**: what the strips and the names at the left of the clips share.
- **`bar`**: along the top, and the same whichever track is chosen: tempo, time signature,
  metronome, count-in, transport, place, loop, whether the computer's keys play notes, a light for
  MIDI that comes in, and the most of its time that the sound has just taken. The numbers can be typed
  or dragged.
- **`routes`**: the menu of a track, of where it goes, and of what it moves and whose notes it has.
- **`target`**: what a curve, or an output of another track's plug-in, can move, in words and menus.
- **`desk`**: what the window shows. **View > Show Piano** has a piano at its foot too, except under the
  piano roll. The tracks and their clips are **`arrangement`**, their names and
  faders at the left are **`heads`**. A right-click on a track or a clip opens a menu of it, and a
  double-click on a track's name renames it. A drag along the tracks selects time where there is no clip,
  and with Shift over a clip or the ruler too. On the ruler it draws the loop, moves it by its middle or
  stretches it by either end.
- **`settings`**: the folders of plug-ins, which of those to hide from the menus, which were left out
  and why, the sound and keyboards, and **`appearance`**: dark, light or what the system is. The plug-ins come from **`library`**, which looks for them
  without holding the app up, and go in the menus by **`choices`**, by maker.
- **`splash`**: in place of the window the first time, how far it is with the plug-ins.
- **`about`**: as in every plug-in, with what to copy into a report of a problem.
- **`waves`**: the waveforms of the sound files in the song, which a thread of its own reads. Files are
  dropped on an audio track, or anywhere else to make one. A drag of either end of a clip cuts it, and
  one past the end of its file loops it.
- **`lane`**: a curve of a track or of the whole mix: its volume, its pan, a parameter of a plug-in on
  it or the level of a send. The A beside its name opens it under the track. A click adds a point, on
  the beat unless Alt is down, a drag moves one, finely with Shift, and Delete removes the last one
  clicked.
- **`roll`**: the notes of one clip. A double-click on a clip opens it, and one where there is none
  makes a new clip. In it a double-click adds a note, which is longer if the second click drags, and
  with the pencil one click does. **B** switches between the two. A
  drag over nothing selects what it goes around, with Shift as well as the rest. Cut, copy, paste and
  duplicate have their usual keys. Alt-drag copies, as does Ctrl-drag on Linux, where a desktop may
  keep Alt for itself. Alt pressed during a drag leaves the grid. The arrow keys move notes by a grid
  step or a semitone, or by an octave with Shift.
- **`main`**: the app, which starts itself again as the engine, to export and as the scanner.

It keeps its settings, and a song that was never saved, in `~/.config/MuchQ/Studio` on Linux and in
`~/Library/Application Support/MuchQ/Studio` on a Mac. A song is a folder that ends in `.mqstudio`.

## Plug-ins from other makers

It is for any VST3. These were found, loaded, played, moved by a curve, shown in their windows,
saved, opened again and exported, on Linux. None has been tried on a Mac yet.

| | Version | |
|---|---|---|
| Dexed | 0.9.8 | In CI |
| Dragonfly Reverb | 3.2.10 | All four. The plate is in CI |
| Surge XT, and its effects | 1.3.4 | Two exports differ, as its oscillators run free |
| Zam Plugins | 4.2 | ZamEQ2 puts out no sound as it starts, only numbers that aren't any, which Studio mutes |
| DPF Plugins | 1.7 | |
| LSP Plugins | 1.2.16 | About half of its 178 were tried |

`others_test` is what tried them. This does the same with a folder of others:

```bash
bazel test //domains/media/apps/studio:others_test --test_env=PLUGINS=/folder --test_output=all
```
