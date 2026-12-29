# Hopscotch

An echo that follows the song's tempo. Each repeat is a square chalked on the playground, where it
lands and as big as it is loud, and a stone hops from one to the next.

![Repeats every dotted eighth, each at 70% of the last](docs/working.png)
![Ping-pong, from side to side](docs/ping_pong.png)
![About: click it for a ring, and its echoes](docs/about.png)

**On a Mac:** [download Hopscotch 1.0.0](https://github.com/muchq/MoonBase/releases/tag/hopscotch-v1.0.0)
(the `.pkg` under **Assets**), for macOS 26 or later on Apple silicon. It installs the VST3 and the
Audio Unit for you alone, without a password. Restart your DAW to load it.

To remove it, press ⇧⌘G in Finder and paste `~/Library/Audio/Plug-Ins`. Delete
`VST3/Hopscotch.vst3` and `Components/Hopscotch.component`, then restart your DAW. Your presets stay.

**On Linux:** for x86_64, from Ubuntu 22.04 or Debian 12 on. This installs Hopscotch 1.0.0, or
updates it. An update that fails leaves the old one. Rescan in your DAW to load it.

```sh
(
  set -e
  mkdir -p ~/.vst3
  cd ~/.vst3
  new=$(mktemp -d .Hopscotch.XXXXXX)
  trap '[ -e Hopscotch.vst3 ] || [ ! -e $new/old ] || mv $new/old Hopscotch.vst3; rm -rf $new' EXIT
  wget -nv -O $new/download https://github.com/muchq/MoonBase/releases/download/hopscotch-v1.0.0/Hopscotch-1.0.0-linux-x86_64.tar.gz
  tar -xzf $new/download -C $new
  [ ! -e Hopscotch.vst3 ] || mv Hopscotch.vst3 $new/old
  mv -T $new/Hopscotch.vst3 Hopscotch.vst3
)
```

It needs X11 or XWayland, FreeType and Fontconfig, which desktops already have. To remove it,
delete `~/.vst3/Hopscotch.vst3`. Your presets stay.

To build it instead:

```sh
bazel test //domains/media/apps/hopscotch/...
bazel build --remote_download_outputs=toplevel //domains/media/apps/hopscotch:Hopscotch_vst3    # Linux
bazel build --remote_download_outputs=toplevel //domains/media/apps/hopscotch:Hopscotch_macos   # both macOS bundles
```

[Moono's README](../moono/README.md) says how to install a bundle and what the presets
do. Hopscotch's are in a folder of the same kind, named `Hopscotch`.

## Sound

- **Sync** is the note from one repeat to the next, at the song's tempo. **Off** leaves it to
  **Time**, from 1 ms to 4 s. A note longer than 4 s, such as a bar under 60 BPM, is halved until it
  fits, so it stays on the beat.
- **Feedback** is how loud each repeat is next to the one before. At 0% there is one repeat. At 100%
  they never fade, and what you add piles up until it saturates, about 6 dB over full scale.
- **Low Cut** and **High Cut** thin out the repeats, and more so each time round. They leave the
  sound that comes in alone. Each falls by 12 dB an octave.
- **Ping-Pong** sends the repeats left, then right, and so on, wherever the sound is. A mono track
  has no sides, so there it does nothing.
- **Mix** goes from what comes in, at 0%, to only the repeats, at 100%. Use 100% on a return track.

**Changing the time slides in pitch**, as a tape echo does: up when it gets shorter and down when it
gets longer, by an octave at most. A long way takes a while: from 4 s to 1 s takes about three
seconds. The same goes for a change of tempo. With nothing left to hear, it changes at once.

Repeats land on the sample, and nothing comes out late. The host is told how long they take to fade
by 80 dB, the ringing of the cuts included, so an export can wait for them. With Sync on, it is told
the longest they could take at any tempo, so an export may end in silence. After the time gets
shorter, the old one counts until the slide is over. At 100% feedback they take forever, and the host
decides when to stop.

## The window

- **The squares** are the repeats, to the scale under them, which is closer together the further it
  goes. In ping-pong the left ones are higher.
- **Chalk dust** is what comes in, blowing across as time passes. Each square lights up as the
  sound gets to it.
- **Drag the first square** across to set the time, or with **Sync** on, the note.
- **Drag the stone** up or down for the feedback. Double-click either to put it back.
- Pink is what you set. The rest of the box of chalk is for show.
- **Its mark** is three squares and a stone.

## Code

`scene.h` is the picture and `chalk.h` what it is drawn with. The sound is
[`delay.h`](../../libs/audio/dsp/delay.h), without any JUCE, and the rest is from
[`libs/audio`](../../libs/audio/README.md) too.
