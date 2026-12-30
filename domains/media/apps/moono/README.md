# Moono

A one-voice subtractive synth: a VST3 and an app on Linux x86_64, and a VST3, an Audio Unit and
an app on macOS 26 or later with Apple silicon. CI builds the macOS bundles,
and runs `auval` on them when their build or packaging changes. Moono hasn't been
checked in Ableton Live yet; its predecessor, Monosynth, passed. Built on JUCE 9 through
[rules_juce](https://github.com/muchq/rules_juce).

![The editor as it opens](docs/initial.png)
![A pulse over a square sub, with three copies in unison, a band-pass filter and a sample-and-hold LFO on pulse width, tune and cutoff](docs/routed.png)
![The filter type menu, open](docs/filter_type.png)
![The FX row, open](docs/fx.png)
![About: click the moon to pluck its ring](docs/about.png)
![The app: the same editor over a piano](docs/app.png)

**On a Mac:** [download Moono 1.1.0](https://github.com/muchq/MoonBase/releases/tag/moono-v1.1.0)
(the `.pkg` under **Assets**), for macOS 26 or later on Apple silicon. It installs the VST3 and the
Audio Unit for you alone, without a password. Restart your DAW to load it.

To remove it, press ⇧⌘G in Finder and paste `~/Library/Audio/Plug-Ins`. Delete
`VST3/Moono.vst3` and `Components/Moono.component`, then restart your DAW. Your presets stay.

**On Linux:** for x86_64, from Ubuntu 22.04 or Debian 12 on. This installs Moono, or updates it, with
[`muchq-plugins`](../installer_linux/README.md). Add `--beta` at the end for a beta. Rescan in your DAW to load it.

```sh
wget -nv -O - https://raw.githubusercontent.com/muchq/MoonBase/main/domains/media/apps/installer_linux/muchq-plugins | python3 -I - install moono
```

It needs X11 or XWayland, FreeType, Fontconfig and Python, which desktops already have. To remove it,
delete `~/.vst3/Moono.vst3`. Your presets stay.

To build it instead:

```sh
bazel test //domains/media/apps/moono/...
bazel build --remote_download_outputs=toplevel //domains/media/apps/moono:Moono_vst3   # Linux
bazel build --remote_download_outputs=toplevel //domains/media/apps/moono:Moono_macos      # the macOS bundles
```

To play it, copy the bundle out of `bazel-bin/domains/media/apps/moono/`:

- **Linux:** `Moono.vst3` to `~/.vst3`.
- **macOS:** from `Moono_macos/`, `Moono.vst3` to `~/Library/Audio/Plug-Ins/VST3` and
  `Moono.component` to `~/Library/Audio/Plug-Ins/Components`. Use `cp -RL`, then
  `chmod -R u+w` and `codesign --force --sign -` on each copy.

**Coming from Monosynth?** Keep it installed for your old projects. Moono is a
separate plug-in, so it won't open Monosynth's instances or their automation.

## Without a DAW

Moono is an app of its own too, on the same release, with the same presets.

- **On a Mac:** unzip `Moono-1.1.0-app.zip`, move Moono to your Applications folder and open it.
- **On Linux:** unpack `Moono-1.1.0-app-linux-x86_64.tar.gz` and run `Moono`. It needs ALSA as well,
  which desktops already have.

It plays every MIDI keyboard you plug in, with nothing to set up. Without one, click the piano or use
your computer's keys: `A` to `;` are the white keys, the row above has the black ones, and `Z` and
`X` change the octave. **Audio and MIDI** chooses the sound output, the buffer and the MIDI inputs.
It opens with the sound and the settings you left. On Linux, restart it to see a sound output that you
connect later.

## Sound

Saw, pulse or triangle, a sub oscillator and noise, into a filter, into an envelope for
loudness. A second envelope is there for the filter or anything else.

- The newest held note plays. Releasing it returns to the one before.
- Unison plays up to seven copies of the oscillator, about as loud together as one.
  Detune is how far apart they are, up to a semitone each way. Two make a reese, as in
  Reese Bass. The sub stays one clean tone.
- The sub is a square, triangle or sine, one or two octaves down. It starts at 0%.
- Noise is white, and at 100% as loud as the oscillator. The filter shapes it with the rest, as
  in Grit Bass. It starts at 0%, and every note has the same noise.
- The filter is a low-pass, high-pass, band-pass or notch, at 12, 24 or 48 dB per
  octave. A band-pass splits that between its two sides, and a notch gets wider
  instead. Resonance peaks as loud at every slope, and narrows a notch.
- Key Track moves the cutoff with the note, about middle C. At 100% every note is as
  bright as the next.
- Drive pushes the filter's output into soft clipping, by up to 24 dB. It gets louder
  as well as thicker.
- Overlapping notes are legato: the pitch glides and the envelopes carry on.
- Retrigger starts every key pressed afresh, oscillator and all, even while another
  sounds. A line of short notes then has the same attack on each, as in Psy Bass. The
  LFO runs on, so sync it if it moves anything.
- Glide has two modes. Legato glides only between overlapping notes. Always glides
  between separate ones too, from wherever the last one had got to.
- The pitch wheel bends two semitones. The sustain pedal holds notes.

### FX

The **FX** row at the bottom has a delay and then a reverb, for the whole sound. Click its bar to
open it. The bar shows which of them is on even when it is shut, and both start off.

- **Delay** echoes in time with the song, a dotted eighth to begin with. Turn Sync off to set Time in
  seconds. Ping-Pong sends each echo to the other side from the last.
- **Reverb** goes from a 3 m closet to a 40 m cathedral. It is [Belfry](../belfry/README.md)'s, without
  the bats.
- Moono is one sound in the middle. Ping-Pong or the reverb makes it wide, as in Dub Chime and Far
  Side.
- Each control is a host parameter, but no source can be dragged onto one.
- A project remembers whether the row was open. A preset doesn't.

### Routing

The LFO, the two envelopes, velocity and the mod wheel can each move Tune, Pulse Width, Cutoff,
Resonance, Level, and the levels of the sub and the noise, any number at once, whatever the wave.

- **Route:** drag **LFO**, **Envelope 1**, **Envelope 2**, **Velocity** or **Mod Wheel** onto a
  knob.
- **Set how far:** drag the small mark by the knob: round for the LFO, a triangle for Envelope 1,
  a diamond for Envelope 2, a star for velocity and a square for the wheel. Below zero it moves the
  other way, and the mark is underlined.
- **Unroute:** double-click the mark.

The line at the bottom of the window says the same as you go. Pulse Width only matters to
the pulse, so on the other waves it is gray and reads "Pulse only".

The arcs inside a knob show the range each source covers. The LFO swings both ways
from the knob, and the rest move it one way. Envelope 1 always shapes the loudness
too. Envelope 2 starts unrouted. Drag it onto Cutoff to pluck the filter while the note
holds, as in Tech Bass. Every control and depth is a host parameter, so it can be automated.

- **Velocity** is how hard the key is struck. On Cutoff it gives a line accents, as in Accent Bass.
  It always sets the loudness too. A held note you go back to keeps the last key's velocity.
- **Mod Wheel** moves the note that plays, and stays put between notes. In most of the basses it
  already opens the filter. At rest it does nothing.

The LFO is a triangle, square, rising or falling saw, or one of five that are random:

- **S & H** (sample and hold) jumps to a new level each cycle, and **Smooth** glides there.
- **Perlin** wanders without steps.
- **Walk** jumps too, but never far from its last level.
- **Coin Flip** is all the way up or all the way down.

The levels come in the same order each time Moono loads.

**Sync** ties the LFO to the host's tempo: a cycle lasts from 4 bars down to a 1/32
triplet, and Rate goes gray.

- While the song plays, its position alone says where the LFO is. A wobble lands in
  the same place each time, wherever you start from, and so do the random levels.
- While it is stopped, the LFO runs on at the song's tempo.
- A host that gives no tempo leaves it at the last one, or 120 BPM.
- Bars are counted from the start of the song in the time signature of the moment, so
  after a change of signature a synced cycle may not start on a bar line.

For pulse-width modulation in the style of the SH-101, choose the pulse: the LFO
starts out on Pulse Width. Send the envelope there instead for its other mode.

Drag the planet to set the filter: sideways for cutoff, up for resonance.
Double-click it, or any knob, to put it back.

`patch.h` says what a sound is made of and what can move what, and `voice.h` plays it.
Neither has any JUCE. Their parts come from [`libs/audio`](../../libs/audio/README.md).
[Inside Moono](docs/ARCHITECTURE.md) draws it, and [how the synths fit
together](../../libs/audio/docs/ARCHITECTURE.md) says where to start on a change.

`sounds_test` plays every built-in sound against `testdata/sounds.s16`. After
changing one on purpose, copy the new `sounds.s16` from the test's `test.outputs`
over it.

## Presets

The bar at the top steps through the sounds and saves them. Its name opens a menu
of the built-in ones and yours.

- **Yours are files,** one each, in `~/Library/Application Support/MuchQ/Moono/Presets` on
  macOS and `~/.config/MuchQ/Moono/Presets` on Linux. Copy one in and it joins the menu.
  Any from an older version, in `~/Library/Audio/Presets/MuchQ/Moono`, are copied there once.
  If one can't be saved, [a message](docs/save_failed.png) says which folder to check.
- **Name one "Default"** and new instances open with it.
- **A project keeps its own sound,** and which preset it came from, whatever
  happens to the file.
- **Deleting** moves the file to a `Deleted` folder beside the rest.
- Stepping to another preset drops any changes you haven't saved.

**The dice** make a new sound at random, and the amount beside them says how much of
one. 100% changes everything but the level, tuning and how it plays. Up to 50% only the
knobs move, that far toward the new sound. What velocity and the wheel do is left
alone, and so is FX.
The arrow brings back the sound before.

`factory_sounds.cc` has the built-in sounds, as differences from the defaults.
`chances.cc` says where a random one may land.

## Visual language

Deep Space in Light, from [TippyCasts](../podcasts_ios/README.md), with its nebula
and planet. The shared colours are in
[`libs/audio/ui/look.h`](../../libs/audio/ui/look.h), and the pictures and
sources' in [`space.h`](../../libs/audio/ui/space.h).
`editor_test.cc` and the shared `editor_checks.cc` enforce the rules marked ✓.

- ✓ **Blue is what the player set.** Violet and a round mark are the LFO, rust and a
  triangle Envelope 1, teal and a diamond Envelope 2, crimson and a star velocity, olive and
  a square the mod wheel.
- **The picture is the sound.** The mist is the filter's response, the bank behind it
  sketches Envelope 1, the planet climbs with resonance, and its moon goes round
  with the LFO.
- ✓ **One light**, from the upper left, as on the planet. Raised things move or
  press, sunken ones hold something. `libs/audio/ui/surface.cc` shades them all in
  code.
- **Frosted glass**: the nebula glows through the panel, and shows clear only in
  the window.
- **One control, one shape.** Name above, control, reading below.
- ✓ **Text reads anywhere on the panel**, at WCAG AA or better.
- ✓ **One typeface**, bundled so every host draws the same, in one weight and size.
  Only About and Licenses have larger titles.
- ✓ **A moon marks the family**, beside the plug-in's name over "muchq", at the left of
  the preset bar. Moono's is one crescent. It is flat, in the theme's ink like the name.
- ✓ **An 8-pixel grid**, for every control's edges.

The editor test leaves pictures of the editor in its `test.outputs`.

## Licensing

Moono's own code is Apache-2.0, like the rest of this repo. JUCE is not:

- **Our builds** use JUCE 9 under the free Starter tier of its
  [commercial license](https://juce.com/legal/juce-9-licence/). For an individual
  it allows up to $20,000 of revenue or funding from JUCE-based work in any 12
  months. Past that, move to a paid tier or stop distributing.
- **Your own builds** need your own choice: JUCE's commercial license or AGPL-3.
- **No GPL or AGPL dependencies.** The commercial license forbids anything that
  would put JUCE under terms like those.

**Licenses**, in the menu after the presets, has the notices for everything compiled in.
