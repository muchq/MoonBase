# Belfry

A reverb from the top of a bell tower. The tail is a flock of bats that leaves the bell for the
moon, and gets there when the sound has faded. Turn up **Bats** and some of them take it with them,
an octave at a time.

![A tower 20 m across, with bats where the sound has got to](docs/working.png)
![Most of the bats take off](docs/bats.png)
![About: click it to ring the bell](docs/about.png)

**On a Mac:** [download Belfry 1.0.1](https://github.com/muchq/MoonBase/releases/tag/belfry-v1.0.1)
(the `.pkg` under **Assets**), for macOS 26 or later on Apple silicon. It installs the VST3 and the
Audio Unit for you alone, without a password. Restart your DAW to load it.

To remove it, press ⇧⌘G in Finder and paste `~/Library/Audio/Plug-Ins`. Delete
`VST3/Belfry.vst3` and `Components/Belfry.component`, then restart your DAW. Your presets stay.

**On Linux:** for x86_64, from Ubuntu 22.04 or Debian 12 on. This installs Belfry, or updates it, with
[`muchq-plugins`](../installer_linux/README.md). Add `--beta` at the end for a beta. Rescan in your DAW to load it.

```sh
wget -nv -O - https://raw.githubusercontent.com/muchq/MoonBase/main/domains/media/apps/installer_linux/muchq-plugins | python3 -I - install belfry
```

It needs X11 or XWayland, FreeType, Fontconfig and Python, which desktops already have. To remove it,
delete `~/.vst3/Belfry.vst3`. Your presets stay.

To build it instead:

```sh
bazel test //domains/media/apps/belfry/...
bazel build --remote_download_outputs=toplevel //domains/media/apps/belfry:Belfry_vst3    # Linux
bazel build --remote_download_outputs=toplevel //domains/media/apps/belfry:Belfry_macos   # both macOS bundles
```

[Moono's README](../moono/README.md) says how to install a bundle and what the presets
do. Belfry's are in a folder of the same kind, named `Belfry`.

## Sound

- **Size** is how far sound goes between walls, from a 3 m closet to 40 m. A smaller one is denser
  and more coloured.
- **Decay** is how long the tail takes to fall by 60 dB, from 0.3 to 30 seconds. It never grows,
  whatever the settings.
- **Pre-Delay** holds the tail back, by up to 250 ms.
- **Damping** makes the highs fade sooner. At 100% the very highest take a tenth of the time.
- **Low Cut** thins out the tail by 12 dB an octave. It leaves the sound that comes in alone.
- **Flutter** is how far the walls sway. At 0% the tail is still, and in a small tower it rings.
  Turned up, it wavers in pitch like an old chorus. With any at all, the very highest notes fade
  sooner, most of all in a small tower with a long decay.
- **Bats** is how much of the tail takes off. Short grains of it are played back twice as fast, so
  they come out an octave higher, go round again, and climb until there is no higher to go. The
  more that fly, the sooner the note itself is gone. At 0% none do.
- **Width** goes from the same on both sides to nothing in common. In mono nothing cancels at
  either end.
- **Mix** goes from what comes in, at 0%, to only the tail, at 100%. Use 100% on a return track.

A held sound comes out as loud whatever the size and decay, so a long tail starts quieter than a
short one. Changing the size or the pre-delay bends the tail in pitch while the walls move.

Nothing comes out late. The host is told how long the tail takes to fall by 80 dB, so an export can
wait for it. It keeps going, unheard, through a bypass.

## The window

- **The bats** are the tail, to the scale under them, which is closer together the further it goes.
  They get smaller as it fades. The small ones are the highs, so **Damping** keeps them from getting
  far.
- **The bell swings** with what comes in, and each bat beats its wings when the sound gets to it.
- **Drag the bell** down for a larger tower.
- **Drag the moon** across for the decay. Double-click either to put it back.
- Bats with shining eyes are the ones that take off.

## Code

`scene.h` is the picture and `night.h` what is in it. The sound is
[`reverb.h`](../../libs/audio/dsp/reverb.h), without any JUCE, and the rest is from
[`libs/audio`](../../libs/audio/README.md) too.

It is a feedback delay network: three scatters of sixteen delays, then sixteen more that feed each
other through a Hadamard matrix.
