# Quokka

A limiter for the end of a mix. Pull the threshold down and it gets louder, without
going over the ceiling. A quokka stands in for the sound, and the ceiling is a beam
over its head.

![Turning a mix down by up to 6 dB](docs/working.png)
![Squashed by 26 dB, and still smiling](docs/squashed.png)
![About: click it to hop](docs/about.png)

**On a Mac:** [download Quokka 1.0.1](https://github.com/muchq/MoonBase/releases/tag/quokka-v1.0.1)
(the `.pkg` under **Assets**), for macOS 26 or later on Apple silicon. It installs the VST3 and the
Audio Unit for you alone, without a password. Restart your DAW to load it.

To remove it, press ⇧⌘G in Finder and paste `~/Library/Audio/Plug-Ins`. Delete
`VST3/Quokka.vst3` and `Components/Quokka.component`, then restart your DAW. Your presets stay.

**On Linux:** for x86_64, from Ubuntu 22.04 or Debian 12 on. This installs Quokka 1.0.1, or updates
it. An update that fails leaves the old one. Rescan in your DAW to load it.

```sh
(
  set -e
  mkdir -p ~/.vst3
  cd ~/.vst3
  new=$(mktemp -d .Quokka.XXXXXX)
  trap '[ -e Quokka.vst3 ] || [ ! -e $new/old ] || mv $new/old Quokka.vst3; rm -rf $new' EXIT
  wget -nv -O $new/download https://github.com/muchq/MoonBase/releases/download/quokka-v1.0.1/Quokka-1.0.1-linux-x86_64.tar.gz
  tar -xzf $new/download -C $new
  [ ! -e Quokka.vst3 ] || mv Quokka.vst3 $new/old
  mv -T $new/Quokka.vst3 Quokka.vst3
)
```

It needs X11 or XWayland, FreeType and Fontconfig, which desktops already have. To remove it,
delete `~/.vst3/Quokka.vst3`. Your presets stay.

To build it instead:

```sh
bazel test //domains/media/apps/quokka/...
bazel build --remote_download_outputs=toplevel //domains/media/apps/quokka:Quokka_vst3    # Linux
bazel build --remote_download_outputs=toplevel //domains/media/apps/quokka:Quokka_macos   # both macOS bundles
```

[Moono's README](../moono/README.md) says how to install a bundle and what the presets
do. Quokka's are in a folder of the same kind, named `Quokka`.

## Sound

- **Threshold** is the level that comes out at the ceiling. Everything is raised by the
  difference, and whatever would then go over is turned down.
- **Ceiling** holds for the wave between the samples too, its true peak, as streaming
  services measure it, right up to half the sample rate. A lower ceiling, or the end of
  a bypass, takes up to 30 ms to hold, as any faster would click.
- **Auto** lets go of a passing peak quickly, and slowly after a loud passage, so a held
  bass note stays clean. Off, **Release** is the time in which about two thirds of the
  reduction goes.
- Both sides are turned down together, so the stereo picture stays put.
- Below the threshold, only the level changes. The exception is steady noise in the top
  3% of the range, above 23 kHz at 48 kHz. Its true peak is partly a guess, so within
  2 dB of the threshold it can turn both sides down by about 1 dB.

It looks 1.5 ms ahead, to be down before a peak arrives, and comes out 2 ms late at
48 kHz. The host is told, and a bypass is just as late. It aims 0.1 dB under the ceiling,
as the wave between samples can only be worked out so closely.

There is no dither yet, so for a 16-bit file use your host's.

## The window

- **The quokka is as tall as the sound that comes out,** on the scale at the right.
- **It is as wide as if it had the height it wants,** so the harder the limiting, the
  flatter the quokka.
- **The creeper on the beam** is how far the sound was turned down over the last five
  seconds, to the same scale. The tag says the most of it lately.
- **Drag the quokka up** for louder, or **the beam** to set the ceiling. Double-click
  either to put it back.
- **The sign** has a new quote each time the window opens, from people long out of copyright.
- **Its mark** is a full moon with ears and a face.

## Code

`scene.h` is the picture. The sound is [`limiter.h`](../../libs/audio/dsp/limiter.h), without
any JUCE, and the rest is from [`libs/audio`](../../libs/audio/README.md) too.
