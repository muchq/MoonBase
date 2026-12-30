# Polymoon

[Moono](../moono/README.md)'s sound for chords: eight notes at once, two
oscillators, and an envelope of its own for the filter or anything else.

![A chord on two oscillators in unison, with every source routed](docs/chord.png)
![The FX row, open](docs/fx.png)
![About: click it to throw the moons out](docs/about.png)

**On a Mac:** [download Polymoon 1.2.0](https://github.com/muchq/MoonBase/releases/tag/polymoon-v1.2.0)
(the `.pkg` under **Assets**), for macOS 26 or later on Apple silicon. It installs the VST3 and the
Audio Unit for you alone, without a password. Restart your DAW to load it.

To remove it, press ⇧⌘G in Finder and paste `~/Library/Audio/Plug-Ins`. Delete
`VST3/Polymoon.vst3` and `Components/Polymoon.component`, then restart your DAW. Your presets stay.

**On Linux:** for x86_64, from Ubuntu 22.04 or Debian 12 on. This installs Polymoon, or updates it, with
[`muchq-plugins`](../installer_linux/README.md). Add `--beta` at the end for a beta. Rescan in your DAW to load it.

```sh
wget -nv -O - https://raw.githubusercontent.com/muchq/MoonBase/main/domains/media/apps/installer_linux/muchq-plugins | python3 -I - install polymoon
```

It needs X11 or XWayland, FreeType, Fontconfig and Python, which desktops already have. To remove it,
delete `~/.vst3/Polymoon.vst3`. Your presets stay.

To build it instead:

```sh
bazel test //domains/media/apps/polymoon/...
bazel build --remote_download_outputs=toplevel //domains/media/apps/polymoon:Polymoon_vst3    # Linux
bazel build --remote_download_outputs=toplevel //domains/media/apps/polymoon:Polymoon_macos   # the macOS bundles
```

Moono's README says how to install a bundle and what the presets and the dice do.
Polymoon's presets are in a folder of the same kind, named `Polymoon`.

## Without a DAW

Polymoon is an app of its own too, on the same release, with the same presets.

- **On a Mac:** unzip `Polymoon-1.2.0-app.zip`, move Polymoon to your Applications folder and open it.
- **On Linux:** unpack `Polymoon-1.2.0-app-linux-x86_64.tar.gz` and run `Polymoon`. It needs ALSA as well,
  which desktops already have.

[Moono's README](../moono/README.md#without-a-daw) says how to play it.

## Sound

Each note has two oscillators and noise into a filter, in stereo, and an envelope for loudness.

- **Eight notes.** One more takes over the voice released longest ago, or else the
  one held longest, without a click. Striking a sounding note again reuses its voice.
- **Retrigger** starts every key struck as if from silence, even on a voice that still
  sounds. So fast repeats have the same attack on each, as in the plucks. The LFO runs on,
  so sync it if it moves anything.
- **Interval** sets the second oscillator against the first: a hair for a thick
  sound, or up to two octaves.
- **Unison** plays up to seven copies of each oscillator, about as loud together as one.
  **Detune** is how far apart they are, up to a semitone each way. With both
  oscillators on a saw it makes a supersaw, and **Stereo** makes that wide.
- **Noise** is white, and at 100% as loud as one oscillator. The filter shapes it with the
  rest, and it can play alone, as in Solar Wind. A key has the same noise each time it's struck.
- **Glide** slides each new note from the last one struck, held or not.
- **The filter and its drive** are [Moono's](../moono/README.md#sound), one for each
  note. So a driven chord thickens note by note, and its notes don't distort each other.
- **Key Track** starts at 50%. Middle C stays where the knob is.
- **Spread** fans a chord out between left and right. A note struck
  with no other key down is in the middle, so a melody stays there, and each note
  keeps its place until it ends. In mono you hear both sides.
- **Stereo** moves a note's two oscillators apart, the first to the left and the
  second to the right, so that even one note is wide. It needs both to be heard, and
  a little **Interval** makes it widest. It widens the noise too.
- **Velocity**, the knob, is how much softer a soft note is.

## FX

The **FX** row at the bottom has a delay and then a reverb, for the whole sound. Click its bar to
open it. The bar shows which of them is on even when it is shut, and both start off.
They are [Moono's](../moono/README.md#fx), one of each for the whole chord, as in Moonlit Keys and
Cathedral.

## Routing

Drag LFO, Envelope 1, Envelope 2, Velocity or Mod Wheel onto a knob, or drag one of the marks by it.

- **Every note has its own envelopes,** so each one moves its own pitch, filter or
  place in the spread. Envelope 1 always shapes the loudness too.
- **They share one LFO,** so a chord sways together. It can keep to the song, as
  [Moono's](../moono/README.md#routing) does.
- **Each note has its own velocity,** so a chord's hard notes can be its bright ones, as in Accent
  Pluck.
- **They share the mod wheel,** which moves held notes too. In most of the basses and
  some leads it already opens the filter.
- Each pair of source and knob is a parameter a host can automate: 55 in all. A synth
  with many more would want a list of slots instead.

## Code

`patch.h` says what a sound is made of and what can move what, and `synth.h` plays it.
Neither has any JUCE. [Inside Polymoon](docs/ARCHITECTURE.md) draws it, and [how the synths fit
together](../../libs/audio/docs/ARCHITECTURE.md) says where to start on a change.

The picture is Moono's, with a moon for each note that sounds.

## Visual language

[Moono's](../moono/README.md#visual-language) after dark: the same rules, with the
night sky from TippyCasts and brighter colours to show on it. What it adds:

- ✓ **Every knob is a planet**, and a card's knobs are the same one. An LFO's or
  envelope's are its own colour.
- ✓ **Light spills out from under everything that turns, opens or drags**, onto the
  card round it. A knob the sound doesn't use goes dark.
- ✓ **Dropdowns and buttons are nebula**, dark enough to read.
- ✓ **Its mark is three moons**, for Moono's one.
