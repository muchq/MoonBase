# Squish

A compressor with a sidechain. It turns down whatever is over the threshold, by the ratio
you choose, and can listen to one track while it turns down another. A moon sits on the
curve and is squashed as the sound is.

![Turning drums down by about 9 dB](docs/working.png)
![Ducking a bass for a kick in the sidechain](docs/ducking.png)
![About: click it to squeeze the moon](docs/about.png)

**On a Mac:** [download Squish 1.0.0](https://github.com/muchq/MoonBase/releases/tag/squish-v1.0.0)
(the `.pkg` under **Assets**), for macOS 26 or later on Apple silicon. It installs the VST3 and the
Audio Unit for you alone, without a password. Restart your DAW to load it.

To remove it, press ⇧⌘G in Finder and paste `~/Library/Audio/Plug-Ins`. Delete
`VST3/Squish.vst3` and `Components/Squish.component`, then restart your DAW. Your presets stay.

**On Linux:** for x86_64, from Ubuntu 22.04 or Debian 12 on. This installs Squish 1.0.0, or updates
it. An update that fails leaves the old one. Rescan in your DAW to load it.

```sh
(
  set -e
  mkdir -p ~/.vst3
  cd ~/.vst3
  new=$(mktemp -d .Squish.XXXXXX)
  trap '[ -e Squish.vst3 ] || [ ! -e $new/old ] || mv $new/old Squish.vst3; rm -rf $new' EXIT
  wget -nv -O $new/download https://github.com/muchq/MoonBase/releases/download/squish-v1.0.0/Squish-1.0.0-linux-x86_64.tar.gz
  tar -xzf $new/download -C $new
  [ ! -e Squish.vst3 ] || mv Squish.vst3 $new/old
  mv -T $new/Squish.vst3 Squish.vst3
)
```

It needs X11 or XWayland, FreeType and Fontconfig, which desktops already have. To remove it,
delete `~/.vst3/Squish.vst3`. Your presets stay.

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
2. Pick the preset **Duck for the Kick**, or turn **Sidechain** on yourself.
3. In your DAW, choose the kick as Squish's sidechain:
   - **Ableton Live 12:** the sidechain panel is on the left of Squish's device. Choose the kick's
     track under **External Source**, and below it, where on that track to listen.
   - **Bitwig Studio:** click the sidechain icon at the top of Squish's device, and choose the
     kick's track, or just its pad in a Drum Machine.
   - **Elsewhere:** look for a sidechain or key input on the plug-in's window or slot.
4. Drag the line down until the bass dips as far as you like.

The kick is only listened to, never heard through Squish. A mono sidechain works on a stereo
track, and the other way round.

The words under the picture say what Squish is hearing. If they say:

- **The sidechain is silent:** the DAW isn't sending it anything. Nothing is turned down until it
  does, or until you turn **Sidechain** off, but **Makeup** still makes the track louder.
- **There is no sidechain:** the DAW hasn't connected one, so Squish listens to the track itself.

The steps for Live are from [its manual](https://www.ableton.com/en/live-manual/12/using-plug-ins/),
and for Bitwig from [its tutorial](https://www.bitwig.com/learnings/sidechaining-tutorial-49/).

## Sound

- **Threshold** is where it starts to turn down, and **Ratio** by how much: at 4:1, 4 dB more in
  is 1 dB more out. **Knee** is how many decibels it takes to ease from one to the other.
- **Attack** is the time in which about two thirds of a change downwards happens, and **Release**
  the same on the way back. They are the same at any sample rate. An attack under 1 ms also has to
  wait for the wave to rise, and after a deep note stops dead, the release starts up to 60 ms late.
- **Low Cut** keeps bass from setting it off. It is only for what Squish listens to, so nothing
  is cut from what you hear.
- **Makeup** is yours to set, so the level never jumps as you move the threshold.
- **Mix** blends in the untouched sound. At 0%, and at 1:1 with no makeup, nothing changes.
- Both sides are turned down together, by the louder of the two, so the stereo picture stays put.
- It measures the height of the wave and not each swing of it, so a smooth, held bass note stays
  clean at the shortest attack and release. Buzzier ones need longer. They also read a few
  decibels over their peaks.

Nothing comes out late. So the start of a sound gets through before the attack is done, which is
what gives drums their snap. For a ceiling that nothing passes, put
[Quokka](../quokka/README.md) after it.

## The window

It wears [Moono's](../moono/README.md#visual-language) Deep Space in Light, and blue is what you
set here too.

- **The violet line** is what Squish hears, over the last five seconds, and **the mist** is what
  comes out, on the scale beside them. The line shows over everything, to set the threshold by.
- **Night falls** from the top by as much as the sound is turned down, to the same scale. The tag
  says the most of it lately.
- **The curve** is what it makes of each level it hears, before Makeup and Mix. The moon sits at the level now,
  and the more is turned down, the flatter it gets.
- **Drag the blue line** to set the threshold, or **the end of the curve** for the ratio. Double-click
  either to put it back.
- **Its mark** is a full moon under a weight.

## Code

`scene.h` is the picture. The sound is [`compressor.h`](../../libs/audio/dsp/compressor.h), without
any JUCE, and the rest is from [`libs/audio`](../../libs/audio/README.md) too.
