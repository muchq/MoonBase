# Galah

A four-band equalizer. The curve is a wire across the outback, and each band is a bird
on it. Drag a bird, and the wire goes with it.

![A cut, a dip, a bump and a shelf, with the spectrum behind](docs/working.png)
![About: click it to send them up](docs/about.png)

**On a Mac:** [download Galah 1.0.0](https://github.com/muchq/MoonBase/releases/tag/galah-v1.0.0)
(the `.pkg` under **Assets**), for macOS 26 or later on Apple silicon. It installs the VST3 and the
Audio Unit for you alone, without a password. Restart your DAW to load it.

To remove it, press ⇧⌘G in Finder and paste `~/Library/Audio/Plug-Ins`. Delete
`VST3/Galah.vst3` and `Components/Galah.component`, then restart your DAW. Your presets stay.

To build it instead:

```sh
bazel test //domains/media/apps/galah/...
bazel build --remote_download_outputs=toplevel //domains/media/apps/galah:Galah_vst3    # Linux
bazel build --remote_download_outputs=toplevel //domains/media/apps/galah:Galah_macos   # both macOS bundles
```

[Moono's README](../moono/README.md) says how to install a bundle and what the presets
do. Galah's are in a folder of the same kind, named `Galah`.

## Sound

Each band has a frequency, a width and a switch, and up to 18 dB of gain either way.

- **Low Mid** and **High Mid** are bells. Their width, in octaves, is between the points
  with half the gain. A cut undoes a boost of the same size exactly.
- **Low** and **High** are shelves, bells, or cuts of 12, 24 or 48 dB an octave. A shelf
  has half its gain at its frequency.
- A shelf or a cut is as sharp as it can be without a bump at 1.90 oct, where they start.
  Narrower, it has one.
- **With every band flat, what comes out is what went in,** to the last bit.
- It adds no delay.
- A moved control takes about 40 ms to arrive, so nothing clicks, even a narrow band at
  full gain that sweeps while it plays.

Ordinary digital filters get narrower towards the top of the range, up to 13 dB off the
textbook curve. These are fitted to it instead. The worst they are out, up to 20 kHz:

| | 44.1 kHz | 48 kHz | 96 kHz |
|---|---|---|---|
| Bands up to 5 kHz | 1.1 dB | 1.1 dB | 0.1 dB |
| Bands up to 20 kHz | 2.7 dB | 2.0 dB | 0.2 dB |

That is down to −24 dB, and leaves out low cuts above 16 kHz, which have little left to hear.

## The window

- **The wire is what the filters do** at the sample rate you are at, not the textbook's
  curve. A test plays a click through the plug-in and compares them.
- **Drag a bird** to move its band. For a cut, up and down bends the corner. **Scroll** over
  it for the width, and **double-click** to put it back.
- **Click the number under a knob** to type one, such as `2.5k` or `-3`.
- **A wide band has a fat bird,** and one that is off has a sleeping one. A bird sings when
  there is something to hear at its frequency.
- **The hills are the spectrum** of what comes out, from both sides together. They fall by
  30 dB a second. Pink noise is flat, except below about 150 Hz, where they rise to the left.
- The kookaburra is Low, the galah Low Mid, the rainbow lorikeet High Mid and the
  fairy-wren High.

The output level isn't in the wire, only in the hills.

## Code

`scene.h` is the picture and `bird.h` the birds. The sound is
[`equalizer.h`](../../libs/audio/dsp/equalizer.h) and the hills are
[`spectrum.h`](../../libs/audio/dsp/spectrum.h), both without any JUCE. The rest is from
[`libs/audio`](../../libs/audio/README.md) too.
