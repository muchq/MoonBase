# Moonquake

A synth that makes one kick drum at a time, and draws it as you shape it.

![The editor as it opens](docs/initial.png)
![A saw mixed in, folded over by the drive, with a tail that slides on down, a fifth of a second into a hit](docs/folded.png)
![About: click it to kick](docs/about.png)

**On a Mac:** [download Moonquake 1.1.0](https://github.com/muchq/MoonBase/releases/tag/moonquake-v1.1.0)
(the `.pkg` under **Assets**), for macOS 26 or later on Apple silicon. It installs the VST3 and the
Audio Unit for you alone, without a password. Restart your DAW to load it.

To remove it, press ⇧⌘G in Finder and paste `~/Library/Audio/Plug-Ins`. Delete
`VST3/Moonquake.vst3` and `Components/Moonquake.component`, then restart your DAW. Your presets stay.

**On Linux:** for x86_64, from Ubuntu 22.04 or Debian 12 on. This installs Moonquake 1.1.0, or updates
it. An update that fails leaves the old one. Rescan in your DAW to load it.

```sh
(
  set -e
  mkdir -p ~/.vst3
  cd ~/.vst3
  new=$(mktemp -d .Moonquake.XXXXXX)
  trap '[ -e Moonquake.vst3 ] || [ ! -e $new/old ] || mv $new/old Moonquake.vst3; rm -rf $new' EXIT
  wget -nv -O $new/download https://github.com/muchq/MoonBase/releases/download/moonquake-v1.1.0/Moonquake-1.1.0-linux-x86_64.tar.gz
  tar -xzf $new/download -C $new
  [ ! -e Moonquake.vst3 ] || mv Moonquake.vst3 $new/old
  mv -T $new/Moonquake.vst3 Moonquake.vst3
)
```

It needs X11 or XWayland, FreeType and Fontconfig, which desktops already have. To remove it,
delete `~/.vst3/Moonquake.vst3`. Your presets stay.

To build it instead:

```sh
bazel test //domains/media/apps/moonquake/...
bazel build --remote_download_outputs=toplevel //domains/media/apps/moonquake:Moonquake_vst3    # Linux
bazel build --remote_download_outputs=toplevel //domains/media/apps/moonquake:Moonquake_macos   # the macOS bundles
```

[Moono's README](../moono/README.md) says how to install a bundle and what the presets
and the dice do. Moonquake's are in a folder of the same kind, named `Moonquake`.

## Without a DAW

Moonquake is an app of its own too, on the same release, with the same presets.

- **On a Mac:** unzip `Moonquake-1.1.0-app.zip`, move Moonquake to your Applications folder and open it.
- **On Linux:** unpack `Moonquake-1.1.0-app-linux-x86_64.tar.gz` and run `Moonquake`. It needs ALSA as well,
  which desktops already have.

It plays every MIDI keyboard you plug in, with nothing to set up. Without one, click the piano or use
your computer's keys: `A` to `;` are the white keys, the row above has the black ones, and `Z` and
`X` change the octave. **Audio and MIDI** chooses the sound output, the buffer and the MIDI inputs.
It opens with the sound and the settings you left. On Linux, restart it to see a sound output that you
connect later.

## Sound

A sine that falls to its pitch, with a click on the front, into a drive.

- **Pitch** starts **Drop** semitones above **Tune** and lands on it after **Drop Time**.
  **Drop Curve** is how much of the fall comes at once: 0% is even, and more is punchier.
  Tune also reads as the nearest note, with a + or - until
  it is right on it.
- **Tail** is how much further it slides from there to the end, up or down.
- **Key Track** is off to begin with, so every key plays the same kick. On, the pitch
  follows the keys, and C two octaves below middle C plays at Tune.
- **Harmonics** mix the first eight of a triangle, square or saw into the sine, so that a
  small speaker has something to play.
- **Loudness** rises over **Attack**, if there is any, stays up for **Hold**, then falls to
  nothing over **Decay**.
- **Click** is a tick, which is a short tone, or noise. **Tone** is its pitch, or where the
  noise is centred. It is the same noise in every hit.
- **Drive** pushes the kick by up to 24 dB. Soft and hard round it off and cut it off at the
  top, and fold turns it back down again. At 0 dB hard and fold leave it alone, and soft
  still warms it.
- **Velocity** is how much softer a soft hit is. It is also cleaner, as it is driven less.

A hit plays out in full, however short the note, and one at a time: the next one takes over
without a click. Each keeps the sound it was struck with, and only **Level** moves during it.
All Sound Off stops it. The pitch wheel bends two semitones.

## The window

A seismograph's paper, with the last hit on it. Before the first, it shows a full one on the
key that plays at Tune.

- ✓ **The trace is the samples,** played by the same code as the sound, at 48 kHz.
- ✓ **Time goes slower at the front,** as the square of the distance across, for the click and
  the drop to have room.
- ✓ **Every knob changes it.** The part with the click in it is amber.
- ✓ **The red curve is the pitch,** from 20 Hz at the bottom to 16 kHz at the top. **The blue
  one is how far the body swings,** after the drive and the level.
- ✓ **Its corners say what note they are,** where it starts and lands, and where the tail ends
  if there is one. One that would cover another is left out.
- ✓ **Drag a corner** to shape the kick, or double-click it to put it back. It stops at the edge
  of the paper.
- ✓ **The paper is as long as the kick needs,** in steps, and keeps still while you drag.
- ✓ **A line crosses it** as the kick sounds.
- ✓ **Its mark is a cracked moon.**

The rest is [Moono's visual language](../moono/README.md#visual-language) after dark. The
rules marked ✓ are in `editor_test.cc`.

## Code

`kick.h` says what a kick is made of and plays it, without any JUCE. Its `Hertz` and
`Loudness` make both the sound and the curves. `scope.h` is the paper: it finds the knob
setting that puts a corner under the mouse by trying them, so it has no formula to keep in
step with the sound's. [Inside Moonquake](docs/ARCHITECTURE.md) draws it, and [how the synths fit
together](../../libs/audio/docs/ARCHITECTURE.md) says where to start on a change.
