# Toasty

A saturator and distortion, from a little warmth to fully burnt. The harder it is driven, the
browner its toast.

![A tube, driven a little: one side of the wave is flatter than the other](docs/working.png)
![Folding a loud sound back on itself](docs/folded.png)
![About: click the toaster to pop it](docs/about.png)

**On a Mac:** [download Toasty 1.0.0](https://github.com/muchq/MoonBase/releases/tag/toasty-v1.0.0)
(the `.pkg` under **Assets**), for macOS 26 or later on Apple silicon. It installs the VST3 and the
Audio Unit for you alone, without a password. Restart your DAW to load it.

To remove it, press ⇧⌘G in Finder and paste `~/Library/Audio/Plug-Ins`. Delete
`VST3/Toasty.vst3` and `Components/Toasty.component`, then restart your DAW. Your presets stay.

**On Linux:** for x86_64, from Ubuntu 22.04 or Debian 12 on. This installs Toasty 1.0.0, or updates
it. An update that fails leaves the old one. Rescan in your DAW to load it.

```sh
(
  set -e
  mkdir -p ~/.vst3
  cd ~/.vst3
  new=$(mktemp -d .Toasty.XXXXXX)
  trap '[ -e Toasty.vst3 ] || [ ! -e $new/old ] || mv $new/old Toasty.vst3; rm -rf $new' EXIT
  wget -nv -O $new/download https://github.com/muchq/MoonBase/releases/download/toasty-v1.0.0/Toasty-1.0.0-linux-x86_64.tar.gz
  tar -xzf $new/download -C $new
  [ ! -e Toasty.vst3 ] || mv Toasty.vst3 $new/old
  mv -T $new/Toasty.vst3 Toasty.vst3
)
```

It needs X11 or XWayland, FreeType and Fontconfig, which desktops already have. To remove it,
delete `~/.vst3/Toasty.vst3`. Your presets stay.

To build it instead:

```sh
bazel test //domains/media/apps/toasty/...
bazel build --remote_download_outputs=toplevel //domains/media/apps/toasty:Toasty_vst3    # Linux
bazel build --remote_download_outputs=toplevel //domains/media/apps/toasty:Toasty_macos   # both macOS bundles
```

[Moono's README](../moono/README.md) says how to install a bundle and what the presets
do. Toasty's are in a folder of the same kind, named `Toasty`.

## Sound

- **Drive** pushes the sound into the shape, by up to 36 dB.
- **Shape** is what happens to it there:
  - **Tape** bends the peaks over, alike on both sides, for odd harmonics.
  - **Tube** leans to one side, further the louder it is, so there are even harmonics too.
  - **Clip** leaves everything alone up to a level, and cuts it off there.
  - **Fold** turns the peaks back on themselves, for a sound more like a synth's. It gets three
    quarters of the decibels, since the rest would only be noise.
- **Tone** takes the top off the driven sound, at 12 dB an octave. All the way up, it is out of
  the way.
- **Output** turns everything up or down.
- **Mix** blends in the untouched sound. The two line up, so nothing is hollowed out half way,
  though a low **Tone** moves the driven sound a little.

**More drive isn't louder.** A tone up to 3 kHz that peaks at -12 dB comes out as loud at any
drive, in any shape. Quieter sounds still come up as they are driven and louder ones go down, as
with any distortion, so set **Output** by ear if yours are far from that. **Fold** can move most of
a higher note up out of hearing.

**High notes stay clean.** It works at eight times the usual sample rate, so harmonics that don't
fit aren't folded back as wrong notes. For the top C of a piano, at full level and full drive,
anything that is folded back is at least 64 dB under the loudest harmonic.

Everything comes out 47 samples late, which is 1 ms at 48 kHz. The host is told, and lines it up
with the other tracks.

## The window

- **The curve on the toast** is what each height of the wave becomes, from the lowest on the left
  to the highest on the right. It is heavier as far as the sound now goes.
- **The toast browns** as the sound is pushed harder. Bypassed, it is bread again.
- **The lever** is the drive: push it down for more, and double-click to put it back.
- **The wave** is a pure tone as loud as your sound, before and after, without **Tone** and
  **Output**. With nothing playing, it is at -12 dB.

## Code

`scene.h` is the picture. The sound is [`overdrive.h`](../../libs/audio/dsp/overdrive.h), without
any JUCE, and the rest is from [`libs/audio`](../../libs/audio/README.md) too.
