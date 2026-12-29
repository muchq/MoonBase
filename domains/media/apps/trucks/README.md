# Trucks

A percussion synth: noise and metal, shaped until they are hats, cymbals, claps, booms and
rattles.

![Five bounces of noise over a boom, with a board riding them](docs/playing.png)
![About: click it to ollie](docs/about.png)

**On a Mac:** [download Trucks 1.1.0](https://github.com/muchq/MoonBase/releases/tag/trucks-v1.1.0)
(the `.pkg` under **Assets**), for macOS 26 or later on Apple silicon. It installs the VST3 and the
Audio Unit for you alone, without a password. Restart your DAW to load it.

To remove it, press ⇧⌘G in Finder and paste `~/Library/Audio/Plug-Ins`. Delete
`VST3/Trucks.vst3` and `Components/Trucks.component`, then restart your DAW. Your presets stay.

**On Linux:** for x86_64, from Ubuntu 22.04 or Debian 12 on. This installs Trucks 1.1.0, or updates
it. An update that fails leaves the old one. Rescan in your DAW to load it.

```sh
(
  set -e
  mkdir -p ~/.vst3
  cd ~/.vst3
  new=$(mktemp -d .Trucks.XXXXXX)
  trap '[ -e Trucks.vst3 ] || [ ! -e $new/old ] || mv $new/old Trucks.vst3; rm -rf $new' EXIT
  wget -nv -O $new/download https://github.com/muchq/MoonBase/releases/download/trucks-v1.1.0/Trucks-1.1.0-linux-x86_64.tar.gz
  tar -xzf $new/download -C $new
  [ ! -e Trucks.vst3 ] || mv Trucks.vst3 $new/old
  mv -T $new/Trucks.vst3 Trucks.vst3
)
```

It needs X11 or XWayland, FreeType and Fontconfig, which desktops already have. To remove it,
delete `~/.vst3/Trucks.vst3`. Your presets stay.

To build it instead:

```sh
bazel test //domains/media/apps/trucks/...
bazel build --remote_download_outputs=toplevel //domains/media/apps/trucks:Trucks_vst3    # Linux
bazel build --remote_download_outputs=toplevel //domains/media/apps/trucks:Trucks_macos   # the macOS bundles
```

[Moono's README](../moono/README.md) says how to install a bundle and what the presets
and the dice do. Trucks' are in a folder of the same kind, named `Trucks`.

## Without a DAW

Trucks is an app of its own too, on the same release, with the same presets.

- **On a Mac:** unzip `Trucks-1.1.0-app.zip`, move Trucks to your Applications folder and open it.
- **On Linux:** unpack `Trucks-1.1.0-app-linux-x86_64.tar.gz` and run `Trucks`. It needs ALSA as well,
  which desktops already have.

It plays every MIDI keyboard you plug in, with nothing to set up. Without one, click the piano or use
your computer's keys: `A` to `;` are the white keys, the row above has the black ones, and `Z` and
`X` change the octave. **Audio and MIDI** chooses the sound output, the buffer and the MIDI inputs.
It opens with the sound and the settings you left. On Linux, restart it to see a sound output that you
connect later.

## Sound

Three layers go through a shell and then a drive. A hit plays out in full, however short the
note, and a key only matters to it with Key Track up.

- **Noise.** **Grain** thins it from solid hiss to single grains, as beans in a maraca, and
  **Colour** tips it dark or bright.
- **Metal** is the square waves in the drum machines, which fit no scale: the six of the 808,
  the six of the 606, the two that make the 808's cowbell, or the 808's in pairs, each
  multiplying the other, for something denser.
- **Boom** is a sine that starts **Drop** above its pitch and falls to it.
- **Shell** is what they strike: a drum's skin, a plate, a bar or a can, by the pitches each
  rings at. The high ones die first.
- **Type, Slope, Cutoff and Resonance**, one filter each for the noise and the metal, are
  [Moono's](../moono/README.md#sound).
- **Tune** moves every pitch and cutoff together, as if it were a recording played faster.
- **Choke** cuts a hit off as the key comes up, so one patch is a closed hat and an open one.

## Envelopes

Each layer has one, and there is one more to drag onto knobs. None waits for the key.

- **Attack, Hold and Decay**, and **Curve**, from staying up and then dropping to dropping at
  once.
- **Hits** is how many times it strikes, up to 17, **Gap** apart. Four, 10 ms apart, is a clap.
- **Bounce** is how much of its speed each keeps. Below 100% they come closer and softer, as a
  dropped board coming to rest.

## Routing

Drag Envelope, LFO or Velocity onto a knob, by way of a layer's ramp or key if its card is not
the one up. They reach every pitch, cutoff, resonance, level and Decay, the grain and colour, Drop,
the shell, the drive, the width and Tune.

- An envelope that rises on a cutoff opens a crash up after it is struck, as a real one does
  and the machines can't.
- An LFO on S & H with Run on Once is a new level for every hit. With Run off Free, each hit
  has an LFO of its own.
- Velocity on Decay makes a harder hit a longer one.

## Where it comes from

- The 808's metal: Werner, Abel and Smith, [The TR-808 Cymbal](https://speech.di.uoa.gr/ICMC-SMC-2014/images/VOL_2/1453.pdf), 2014.
- The 606's: [Baratatronix](https://www.baratatronix.com/blog/606-cymbal-and-hi-hat-synthesis),
  who also has [the 808's clap](https://www.baratatronix.com/blog/cascadia-808-clap-synthesis).
- Grains: Cook's [PhISEM](https://caml.music.mcgill.ca/~gary/307/week11/node12.html), and the
  numbers for maracas, tambourines and sleigh bells in
  [STK](https://github.com/thestk/stk/blob/master/src/Shakers.cpp).
- What a crash does and an 808 doesn't: Sound On Sound,
  [Analysing Metallic Percussion](https://www.soundonsound.com/techniques/analysing-metallic-percussion) and
  [Practical Cymbal Synthesis](https://www.soundonsound.com/techniques/practical-cymbal-synthesis).

The machines' presets are modelled on their circuits, not measured against one. A 909's cymbals
are recordings, so its ride here is only in that spirit.

## Code

`patch.h` says what a sound is made of and `synth.h` plays it, from `burst.h`, the envelopes,
`sources.h`, the noise and metal, and `shell.h`. None of them has any JUCE.

The sources move the controls 3,000 times a second, at any sample rate, and the voices glide
between. `bazel run //domains/media/apps/trucks:synth_speed` times it.
[Inside Trucks](docs/ARCHITECTURE.md) draws it, and [how the synths fit
together](../../libs/audio/docs/ARCHITECTURE.md) says where to start on a change.

## Visual language

[Moono's](../moono/README.md#visual-language), at a skatepark as the sun goes down. What it adds:

- ✓ **The envelopes are ramps,** as high as their layers are loud, over a time axis that gives the
  front of a hit the most room. Click one for its card, and again for one that
  coincides, or use the card's keys. The spare
  envelope is dashed.
- ✓ **A board rides the one being edited** for as long as a hit plays.
- ✓ **One layer's card at a time**, with knobs the colour of its ramp.
- ✓ **Its mark is a board on two moons.**
