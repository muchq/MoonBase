# MultiEnvelope

Four envelopes and four LFOs for moving other plug-ins. Notes play it, and it makes no sound of its
own: what it makes goes out to whatever you point it at, as signals and as MIDI controllers.

![An ADSR, with the last four seconds of all eight outputs under it](docs/envelope.png)
![An LFO drawn by hand](docs/lfo.png)

**On a Mac:** [download MultiEnvelope 1.0.0](https://github.com/muchq/MoonBase/releases/tag/multienvelope-v1.0.0)
(the `.pkg` under **Assets**), for macOS 26 or later on Apple silicon. It installs the VST3 and the
Audio Unit for you alone, without a password. Restart your DAW to load it.

To remove it, press ⇧⌘G in Finder and paste `~/Library/Audio/Plug-Ins`. Delete
`VST3/MultiEnvelope.vst3` and `Components/MultiEnvelope.component`, then restart your DAW. Your
presets stay.

**On Linux:** for x86_64, from Ubuntu 22.04 or Debian 12 on. This installs MultiEnvelope, or updates
it, with [`muchq-plugins`](../installer_linux/README.md). Add `--beta` at the end for a beta. Rescan
in your DAW to load it.

```sh
wget -nv -O - https://raw.githubusercontent.com/muchq/MoonBase/main/domains/media/apps/installer_linux/muchq-plugins | python3 -I - install multienvelope
```

It needs X11 or XWayland, FreeType, Fontconfig and Python, which desktops already have. To remove it,
delete `~/.vst3/MultiEnvelope.vst3`. Your presets stay.

To build it instead:

```sh
bazel test //domains/media/apps/multienvelope/...
bazel build --remote_download_outputs=toplevel //domains/media/apps/multienvelope:MultiEnvelope_vst3    # Linux
bazel build --remote_download_outputs=toplevel //domains/media/apps/multienvelope:MultiEnvelope_macos   # both macOS bundles
```

[Moono's README](../moono/README.md) says how to install a bundle and what the presets do.
MultiEnvelope's are in a folder of the same kind, named `MultiEnvelope`.

## Moving another plug-in

Put it on an instrument track and play it, or send it the notes of the part it should follow.
Every envelope and LFO then goes out two ways at once, and which one to use depends on what your
DAW can route:

- **As MIDI.** Give an output a number under **CC** and it is sent as that controller, on channel 1.
  Send the track's MIDI to the plug-in you want to move, and map the controller to a knob there.
  A controller has 128 steps, and a new one goes out at most every millisecond. The notes that
  play MultiEnvelope aren't passed on.
- **As a signal.** After its own silent pair, MultiEnvelope has eight outputs of one channel each,
  named **Envelope 1** to **LFO 4**. Each carries its level sample by sample. Use them wherever
  your DAW or another plug-in takes a signal to be moved by: a sidechain, or a modulator that
  follows audio. A DAW can leave any of them off.

A DAW that takes no MIDI from an instrument, as Logic Pro doesn't, leaves the signals.

In [Studio](../../docs/WORKSTATION.md#plug-ins-that-move-others) it is the signals: choose "Move
others instead of being heard" in the track's "To" menu, and then one of its outputs by name under
"Moved by", in the lane of whatever it should move.

The signals aren't sound. An LFO swings a few times a second and an envelope can rest at full
level, so keep them away from your speakers.

Bypassed, it sends every controller to where it rests, and its signals are silent. So a signal
that rests at 1, as an envelope set to **Down** does, is at 0 for as long.

## Envelopes

An envelope goes from 0 to 1 and back. It starts with a note and lets go when the last key comes
up.

- **Shape** is **ADSR** or **Custom**. An ADSR has the four knobs, and a **Bend** for each of
  its three slopes: under zero it moves most at first.
- A custom shape is yours to draw, and **Length** is how long all of it takes. The point with
  the heavy ring is where it waits for the keys to come up. With none, it plays through whatever
  the keys do.
- **Starts** says which notes start it: **Every Note**, or only the **First Note** with no
  other key down, for a line played legato.
- An ADSR that is struck again carries on up from where it had got to. A custom shape does too
  if it starts where it ends. Any other starts from its start.
- **Amount** scales it, and **Way** turns it over: **Down** rests at 1 and dips.

## LFOs

An LFO swings between -1 and 1, or with **Polarity** at **Unipolar**, between 0 and 1.

- **Shape**: Sine, Triangle, Square, Saw Up and Saw Down repeat. **S & H** holds a new random
  level each cycle, and **Smooth** glides between them. **Perlin** wanders smoothly and **Walk**
  in small steps. **Coin Flip** is high or low at random. **Chaos** circles two points without
  ever repeating, about once a cycle. **Custom** is a cycle you draw.
- **Sync** ties a cycle to a note length of the song. It is then at the same place at the same
  bar whenever you play from there. Chaos can only start again where playback does.
- **Run**: **Free** never stops, **Note** starts a cycle with each note, and **Once** plays one
  cycle for a note and stops. Before its first note it waits where a cycle ends.

## The window

It wears [Moono's](../moono/README.md#visual-language) Deep Space in Light, and blue is what you
set here too.

- **The tiles** show what each output did over the last four seconds. Click one to edit it. The
  keys on the card do the same.
- **An ADSR** has a third of the width for each of its times. Drag a corner to set them and the
  sustain, and a slope to bend it. Double-click either to put it back.
- **A custom shape** takes a point wherever you click. Drag a point to move it and a line to bend
  it, and double-click a point to drop it. Click a point of an envelope to make it wait there.
  Hold Shift and drag to draw over what was there. A shape has room for 48 points.
- **The moon** on a shape is where it is now. An LFO with no cycle to draw shows where it has
  been instead.
- **Its mark** is a moon on the peak of an envelope.

Drawn shapes are saved with the project and in your own presets. The built-in sounds leave them
as they are.

## Code

[Inside MultiEnvelope](docs/ARCHITECTURE.md) has how it fits together.
