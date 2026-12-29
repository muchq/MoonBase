# Squish

A compressor with a sidechain. It turns down whatever is over the threshold, by the ratio
you choose, and can listen to one track while it turns down another. A jelly sits on the
curve and is squashed as the sound is.

![Turning drums down by about 9 dB](docs/working.png)
![Ducking a bass for a kick in the sidechain](docs/ducking.png)
![About: click it to squeeze the jelly](docs/about.png)

**On a Mac:** [download Squish 1.0.0](https://github.com/muchq/MoonBase/releases/tag/squish-v1.0.0)
(the `.pkg` under **Assets**), for macOS 26 or later on Apple silicon. It installs the VST3 and the
Audio Unit for you alone, without a password. Restart your DAW to load it.

To remove it, press ⇧⌘G in Finder and paste `~/Library/Audio/Plug-Ins`. Delete
`VST3/Squish.vst3` and `Components/Squish.component`, then restart your DAW. Your presets stay.

To build it instead:

```sh
bazel test //domains/media/apps/squish/...
bazel build --remote_download_outputs=toplevel //domains/media/apps/squish:Squish_vst3    # Linux
bazel build --remote_download_outputs=toplevel //domains/media/apps/squish:Squish_macos   # both macOS bundles
```

[Moono's README](../moono/README.md) says how to install a bundle and what the presets
do. Squish's are in a folder of the same kind, named `Squish`.

## Ducking with a sidechain

To make a bass dip whenever the kick hits:

1. Put Squish on the bass.
2. In your DAW, choose the kick as Squish's sidechain, sometimes called its key input.
3. Pick the preset **Duck for the Kick**, or turn **Sidechain** on yourself.
4. Drag the line down until the bass dips as far as you like.

The kick is only listened to, never heard through Squish. A mono sidechain works on a stereo
track, and the other way round. The words under the picture say what Squish is hearing. If they
say the sidechain is silent, the DAW isn't sending it anything.

## Sound

- **Threshold** is where it starts to turn down, and **Ratio** by how much: at 4:1, 4 dB more in
  is 1 dB more out. **Knee** is how many decibels it takes to ease from one to the other.
- **Attack** is the time in which about two thirds of a change downwards happens, and **Release**
  the same on the way back. They are the same at any sample rate.
- **Low Cut** keeps bass from setting it off. It is only for what Squish listens to, so nothing
  is cut from what you hear.
- **Makeup** is yours to set, so the level never jumps as you move the threshold.
- **Mix** blends in the untouched sound. At 0%, and at 1:1 with no makeup, nothing changes.
- Both sides are turned down together, by the louder of the two, so the stereo picture stays put.
- It measures the height of the wave and not each swing of it, so a held bass note stays clean
  at the shortest attack and release.

Nothing comes out late. So the start of a sound gets through before the attack is done, which is
what gives drums their snap. For a ceiling that nothing passes, put
[Quokka](../quokka/README.md) after it.

## The window

- **The yellow** is what Squish hears, over the last five seconds, and **the red** is what comes
  out, on the scale beside them.
- **The icing** drips by as much as the sound is turned down, to the same scale. The tag says the
  most of it lately.
- **The curve** is what comes out for each level that goes in. The jelly sits at the level now,
  and the more is turned down, the flatter it gets.
- **Drag the line** to set the threshold, or **the end of the curve** for the ratio. Double-click
  either to put it back.
- **Its mark** is a full moon under a weight.

## Code

`scene.h` is the picture. The sound is [`compressor.h`](../../libs/audio/dsp/compressor.h), without
any JUCE, and the rest is from [`libs/audio`](../../libs/audio/README.md) too.
