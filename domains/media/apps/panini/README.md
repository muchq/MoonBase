# Panini

A four-band equalizer. Each band is a point on the curve to drag, or a row of knobs.

![A cut, a dip, a bump and a shelf, over the spectrum](docs/working.png)
![The lows cut from the side, and its highs lifted](docs/sides.png)
![Bands with a range: the lines show how far each can go](docs/dynamic.png)
![About: click the mark to press it flat](docs/about.png)

**On a Mac:** [download Panini 1.1.0](https://github.com/muchq/MoonBase/releases/tag/panini-v1.1.0)
(the `.pkg` under **Assets**), for macOS 26 or later on Apple silicon. It installs the VST3 and the
Audio Unit for you alone, without a password. Restart your DAW to load it.

To remove it, press ⇧⌘G in Finder and paste `~/Library/Audio/Plug-Ins`. Delete
`VST3/Panini.vst3` and `Components/Panini.component`, then restart your DAW. Your presets stay.

**On Linux:** for x86_64, from Ubuntu 22.04 or Debian 12 on. This installs Panini 1.1.0, or updates
it. An update that fails leaves the old one. Rescan in your DAW to load it.

```sh
(
  set -e
  mkdir -p ~/.vst3
  cd ~/.vst3
  new=$(mktemp -d .Panini.XXXXXX)
  trap '[ -e Panini.vst3 ] || [ ! -e $new/old ] || mv $new/old Panini.vst3; rm -rf $new' EXIT
  wget -nv -O $new/download https://github.com/muchq/MoonBase/releases/download/panini-v1.1.0/Panini-1.1.0-linux-x86_64.tar.gz
  tar -xzf $new/download -C $new
  [ ! -e Panini.vst3 ] || mv Panini.vst3 $new/old
  mv -T $new/Panini.vst3 Panini.vst3
)
```

It needs X11 or XWayland, FreeType and Fontconfig, which desktops already have. To remove it,
delete `~/.vst3/Panini.vst3`. Your presets stay.

To build it instead:

```sh
bazel test //domains/media/apps/panini/...
bazel build --remote_download_outputs=toplevel //domains/media/apps/panini:Panini_vst3    # Linux
bazel build --remote_download_outputs=toplevel //domains/media/apps/panini:Panini_macos   # both macOS bundles
```

[Moono's README](../moono/README.md) says how to install a bundle and what the presets
do. Panini's are in a folder of the same kind, named `Panini`.

## Sound

Each band has a frequency, a width and a switch, and up to 18 dB of gain either way.

- **Low Mid** and **High Mid** are bells. Their width, in octaves, is between the points
  with half the gain. A cut undoes a boost of the same size exactly.
- **Low** and **High** are shelves, bells, or cuts of 12, 24 or 48 dB an octave. A shelf
  has half its gain at its frequency.
- A shelf or a cut is as sharp as it can be without a bump at 1.90 oct, where they start.
  Narrower, it has one.
- **Channel** puts a band on just the Mid, what the left and right have in common, or just the
  Side, what sets them apart. Cut the lows of the side to keep the bass in the middle, or lift its
  highs for width with the vocal left alone. A mono track is all mid, so a band on the side is
  silent there, and its point is hollow.
- **Range** makes a bell or a shelf move with the sound: as what it works on gets loud, its gain
  goes that much further, up or down. It sets off at the **Threshold** and is there 12 dB above it,
  or later for a range over 8 dB, so that one band never makes a louder sound come out quieter.
  Bands that overlap add up, and can. A negative range tames harshness or boom only while it is
  there; a positive one brings out hits. At 0 the band stays put.
- A band moves for what comes in at its own frequencies, on its own channel, whatever the other
  bands do. It is two thirds of the way after about 11 ms, and as far back after 130 ms. A low and
  narrow one takes longer, as it takes longer to hear.
- **With every band flat and no range, what comes out is what went in,** to the last bit.
- It adds no delay.
- A moved control takes about 40 ms to arrive, so nothing clicks, even a narrow band at
  full gain that sweeps while it plays.

Ordinary digital filters get narrower towards the top of the range, and bells and shelves
end up as far as 13 dB off the textbook curve. These are fitted to it instead. The most they
are out, up to 20 kHz:

| | 44.1 kHz | 48 kHz | 96 kHz |
|---|---|---|---|
| Bands up to 5 kHz | 1.3 dB | 1.2 dB | 0.2 dB |
| Bands up to 20 kHz | 3.9 dB | 2.2 dB | 0.3 dB |

That is down to −24 dB, and leaves out low cuts above 16 kHz, which have little left to hear.

## The window

- **The curve is what the filters do** at the sample rate you are at, not the textbook's. A
  test plays a click through the plug-in and compares them.
- **Drag a point** to move its band. For a cut, up and down bends the corner. **Scroll** over
  it for the width, and **double-click** to put it back.
- **Click the number under a knob** to type one. By itself it is in the unit shown, so `10`
  over `8.00 kHz` is 10 kHz, unless that is further than the knob goes: `500` is 500 Hz.
- **Each band has a colour,** on its point and its card. Under the mouse, a point shows what the
  band does by itself just now, and a bracket for how wide a bell is. One that is off is hollow, where it
  would be if it were on.
- **With a band on the mid or the side, there are two curves:** a solid one for the mid and a dashed
  one for the side. Each point is on its own, and those on both are on the mid's.
- **With a range, the curve moves as you hear it.** The point stays where the band rests, and a
  line from it shows how far the band can go.
- **The spectrum** is of what comes out, from the left and right together. It falls by 30 dB a
  second. Pink noise is flat, except below about 150 Hz, where it rises to the left.

The output level isn't in the curve, only in the spectrum.

## Code

`scene.h` is the picture. The sound is
[`equalizer.h`](../../libs/audio/dsp/equalizer.h) and the spectrum is
[`spectrum.h`](../../libs/audio/dsp/spectrum.h), both without any JUCE. The rest is from
[`libs/audio`](../../libs/audio/README.md) too.
