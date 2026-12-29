# Billionaire

An FM synth for electric pianos, bells, plucks and basses: four operators that modulate
each other, a filter and distortion after them, and eight notes at once.

![A note on two stacks through the filter, with both LFOs routed](docs/playing.png)
![About: click it for other ratios](docs/about.png)

**On a Mac:** [download Billionaire 1.1.0](https://github.com/muchq/MoonBase/releases/tag/billionaire-v1.1.0)
(the `.pkg` under **Assets**), for macOS 26 or later on Apple silicon. It installs the VST3 and the
Audio Unit for you alone, without a password. Restart your DAW to load it.

To remove it, press ⇧⌘G in Finder and paste `~/Library/Audio/Plug-Ins`. Delete
`VST3/Billionaire.vst3` and `Components/Billionaire.component`, then restart your DAW. Your presets stay.

**On Linux:** for x86_64, from Ubuntu 22.04 or Debian 12 on. This installs Billionaire 1.1.0, or updates
it. An update that fails leaves the old one. Rescan in your DAW to load it.

```sh
(
  set -e
  mkdir -p ~/.vst3
  cd ~/.vst3
  new=$(mktemp -d .Billionaire.XXXXXX)
  trap '[ -e Billionaire.vst3 ] || [ ! -e $new/old ] || mv $new/old Billionaire.vst3; rm -rf $new' EXIT
  wget -nv -O $new/download https://github.com/muchq/MoonBase/releases/download/billionaire-v1.1.0/Billionaire-1.1.0-linux-x86_64.tar.gz
  tar -xzf $new/download -C $new
  [ ! -e Billionaire.vst3 ] || mv Billionaire.vst3 $new/old
  mv -T $new/Billionaire.vst3 Billionaire.vst3
)
```

It needs X11 or XWayland, FreeType and Fontconfig, which desktops already have. To remove it,
delete `~/.vst3/Billionaire.vst3`. Your presets stay.

To build it instead:

```sh
bazel test //domains/media/apps/billionaire/...
bazel build --remote_download_outputs=toplevel //domains/media/apps/billionaire:Billionaire_vst3    # Linux
bazel build --remote_download_outputs=toplevel //domains/media/apps/billionaire:Billionaire_macos   # the macOS bundles
```

[Moono's README](../moono/README.md) says how to install a bundle and what the presets
and the dice do. Billionaire's are in a folder of the same kind, named `Billionaire`.

## Without a DAW

Billionaire is an app of its own too, on the same release, with the same presets.

- **On a Mac:** unzip `Billionaire-1.1.0-app.zip`, move Billionaire to your Applications folder and open it.
- **On Linux:** unpack `Billionaire-1.1.0-app-linux-x86_64.tar.gz` and run `Billionaire`. It needs ALSA as well,
  which desktops already have.

It plays every MIDI keyboard you plug in, with nothing to set up. Without one, click the piano or use
your computer's keys: `A` to `;` are the white keys, the row above has the black ones, and `Z` and
`X` change the octave. **Audio and MIDI** chooses the sound output, the buffer and the MIDI inputs.
It opens with the sound and the settings you left. On Linux, restart it to see a sound output that you
connect later.

## Sound

An operator is a wave with a pitch, a level and an envelope. Some are heard. The rest
push the phase of another, which gives that one overtones.

- **Algorithm** is who modulates whom. "4>3>1, 2>1" reads: 4 modulates 3, which
  modulates 1, as does 2. Whatever ends a chain is heard.
- **Wave** is a sine, as FM usually is, or half of one, a triangle, a saw or a square.
  A brighter wave is more harmonics to modulate, or to modulate with.
- **Level** is how loud an operator is if it is heard, and how bright it makes the
  next one if not.
- **Ratio** is which harmonic of the note an operator plays, or 0.5 for the octave
  below, and **Fine** is added to it. Whole ratios sound like strings and pipes, and
  others like bells. A hair of Fine is a slow beat.
- **Each operator has its own envelope.** A modulator that decays faster than what it
  modulates is a sound that starts bright, as a struck or plucked one does.
- **Feedback** is operator 4 bending its own phase, which turns a sine into a saw.
- **Velocity** turns down every operator, so a soft note is duller as well as quieter.
- **Clean Sub** sends operator 1 round the filter and the distortion, straight down the
  middle, for a bass whose bottom holds while the rest moves. The rest loses its lows to
  make way. It does nothing when operator 1 is all there is to hear.
- **Voice Mode** is Poly for up to eight notes, or Mono or Legato for the newest alone.
  Let go of it and the sound goes back to the last key still down. In Mono every key
  starts the sound again and glides from the last. In Legato a key pressed while another
  is down slides there without starting again, and no other glides. The basses and the lead
  are Mono.
- **Spread** and **Glide** are [Polymoon's](../polymoon/README.md#sound). One note stays
  in the middle, where Spread only parts the filter's notches.

Deep modulation of a high note would reach past what the sample rate can hold and fold
back as harsh, out-of-tune partials. So a voice holds modulation back as far as it has
to, leaves out the harmonics of a wave that don't fit, and high notes are a little purer
than low ones.

## Filter

Off to begin with, as FM needs none. It is a model of a transistor ladder, one for each
note, and unlike [Moono's](../moono/README.md#sound) it isn't clean:

- **Each of its four stages saturates,** so a loud sound comes out thicker.
- **Resonance** thins the lows a little, gives way to a loud sound, and at the top sings
  a note of its own. That stops with the note that is played.
- **Drive** pushes the sound into it, without getting much louder.
- **Type** is low, high or band-pass, and **Slope** is two of the poles or all four.
- **Notches** is not the ladder: Drive saturates the sound, and three notches that Cutoff
  moves together hollow it out. Resonance narrows them, and Spread puts them in different
  places on each side.
- **Key Track** is how far the cutoff follows the note. Middle C stays where the knob is.

## Distortion

After the filter. **Drive** tears at the highs harder than the lows, and **Tone** takes off
the top of what that makes. At 0 the sound goes past it untouched.

## Routing

Drag LFO 1 or LFO 2 onto a knob. They reach every ratio, fine and level, feedback, tune,
cutoff, resonance, both drives, tone, the level and the spread, but not the envelopes, glide,
velocity or key track.

Their shapes are [Moono's](../moono/README.md#sound), five of them random. With Sync on and
Run on Free, the same place in a song always gets the same levels, so a bounce matches what
you heard.

**Run** is what a note does to an LFO: nothing, start its cycle, or start it once, after
which it stays where that ends. A falling saw that runs once is a dive on every note.

## Code

`patch.h` says what a sound is made of, with the table of algorithms, and `synth.h`
plays it. `waves.h` has the waves, and the filters and distortion are
`libs/audio/dsp/{ladder,notches,distortion}.h`. None of them has any JUCE. An algorithm is
a set of weights that are smoothed like any knob, so switching one under a held note
doesn't click. [Inside Billionaire](docs/ARCHITECTURE.md) draws it, and [how the synths fit
together](../../libs/audio/docs/ARCHITECTURE.md) says where to start on a change.

## Visual language

[Moono's](../moono/README.md#visual-language), on a control panel left out in the rain:
painted plates, rusting from the edges in, and an amber scope. What it adds:

- ✓ **The scope is the way in.** Each operator is a ball, joined as the algorithm joins
  them. Click one for its card, or use the card's numbers. It is as big as its level, which
  dragging it up or down sets, and shines as its envelope opens. A dot on it is an LFO that
  moves it, and dragging an LFO over it opens its card.
- ✓ **One operator's card at a time**, with knobs the colour of its ball. An envelope is a
  curve as well as knobs: drag its corners, or double-click one to put it back.
- ✓ **The wave behind them** is what they make at the levels they are set to, and the line
  across it is the filter, from 20 Hz to 20 kHz.
- ✓ **Rust stays clear of the text**, which is as easy to read as on the other synths.
- ✓ **What the player set is amber** rather than blue.
- ✓ **Hazard stripes** fill the corner by the presets, clear of the name.
- **Its mark is a full moon.**
