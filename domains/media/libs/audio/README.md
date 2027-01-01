# Audio

What [Moono](../../apps/moono/README.md), [Polymoon](../../apps/polymoon/README.md),
[Billionaire](../../apps/billionaire/README.md), [Moonquake](../../apps/moonquake/README.md),
[Trucks](../../apps/trucks/README.md), [Magpie](../../apps/magpie/README.md),
[Quokka](../../apps/quokka/README.md), [Squish](../../apps/squish/README.md),
[Panini](../../apps/panini/README.md),
[Hopscotch](../../apps/hopscotch/README.md), [Toasty](../../apps/toasty/README.md),
[Belfry](../../apps/belfry/README.md) and [MultiEnvelope](../../apps/multienvelope/README.md) share.
[#1996](https://github.com/muchq/MoonBase/issues/1996) has what comes next.

- **`dsp`**: oscillator, unison, a clean filter, a saturating one and moving notches,
  drive, distortion, an oversampled overdrive of four shapes, a compressor with a
  sidechain, a true-peak limiter, a four-band equalizer, a delay, a reverb, envelope,
  LFO, smoothing, panning, the stack of held keys, and which voice plays each note of a
  chord. No allocation and no locks, so all of it can run on the audio thread. The
  spectrum listens there and is worked out on the editor's. Each part is a library of
  its own: depend on the ones you include.
- **`routing`**: what can move what, and how the depths add up. Each synth supplies
  its own tables of sources and controls. The depths are shared by every voice, and
  a voice brings the levels of its own sources.
- **`presets`**: a plug-in's built-in sounds and the player's own, a file each, and
  which one a project came from. A sound can have a file attached, such as a recording,
  which goes wherever it does. Also new sounds at random, from what each synth says
  chance may do. Uses JUCE.
- **`plugin`**: `Instrument` and `Effect`, the sides of a synth and an effect that face the host,
  and parameters that read well, including one for every route. `Fx` is a delay and a reverb for the
  end of a synth. Uses JUCE.
- **`ui`**: the editor. Knobs with their route marks and a reading to type into, pickers,
  dropdowns, cards, source handles to drag, a picture with handles of its own, a tag for gain
  reduction, the preset bar, the plug-in's name and mark, and the look they share. The key
  after the presets opens **About**, with the version, format and changelog beside a moving
  poster, and **Licenses**, with the terms of all that is compiled in. `ui:space` adds the sky
  by day and by night, for the synths that wear it. Uses JUCE.
- **`app`**: a synth on its own, with no DAW: sound out, every MIDI input, a piano that the
  computer's keys play too, and settings. Uses JUCE.
- **`testing`**: what tests ask about a sound, and checks every plug-in has to pass.

## Making a synth

[How the synths fit together](docs/ARCHITECTURE.md) is the page to read first.

`example` is the smallest whole one. It has six parts:

1. A processor derived from `Instrument`, which fills in notes and rendering, in
   stereo if it wants.
2. An editor derived from `audio::Editor`, which brings its picture, a colour for
   each source, and rows of controls. Its backdrop says which theme it wears.
   Its name and "muchq" come for free, beside a crescent unless it has a mark of its own.
   So do About and Licenses. `poster` gives About a line and a picture of its own
   (see `ui/poster.h`), or it shows the mark.
3. What chance may do, in the `Chances` the processor hands to `Instrument`: every
   parameter is in one of its lists, even if only to be left alone.
4. A `CHANGELOG.md`, with an item to a line under each version, or `Unreleased`. Players
   read it, so say what changed for them.
5. A `docs/icon.icns` for its app, which `<name>_app_test` draws.
6. `synth_plugin` from `synth.bzl`, which builds `<name>_vst3`, `<name>_macos` and the app, `<name>`,
   and runs the checks: notes on their sample, state that survives a session, no
   allocation while playing, sound that stays in range, controls for every
   parameter, random sounds that are heard and end, readable text on the grid,
   private symbols, and that the finished VST3 plays in a host.

## Making an effect

[Quokka](../../apps/quokka/README.md), [Squish](../../apps/squish/README.md),
[Panini](../../apps/panini/README.md), [Hopscotch](../../apps/hopscotch/README.md),
[Toasty](../../apps/toasty/README.md) and [Belfry](../../apps/belfry/README.md) are six. Each has
the same parts but the third and fifth, derives its processor from `Effect`, and is built by
`effect_plugin` from `effect.bzl`. Its checks ask that a bypass is as late as the host is told, and
that no input, however broken, leaves anything infinite.

`song()` has the host's tempo, in an `Effect` as in an `Instrument`.

An `Effect` that asks for `Sidechain::kOptional` has a second input. Its sides are null in a
`Block` when the host leaves it off. Most hosts send silence instead.

## Making a modulator

[MultiEnvelope](../../apps/multienvelope/README.md) is the one there is. It is an `Instrument`
whose own sound is silence, and that names more outputs: one channel each after the first, for
signals that move something else. Those it fills in `RenderMore`, which gets nothing for one that
the host has turned off, and it says `producesMidi` and
fills `Send` with MIDI for the host. `modulator_plugin` from `modulator.bzl` builds it without an
app, and its checks listen to the first of those outputs where a synth's listen to its sound. The
rest of what a synth has to do is its own to test.

Tests of what only one plug-in does stay with it, linked with `<name>_processor`.

Every library here is built with `-fvisibility=hidden`, because plug-ins share a
host. Something moves in here when a second plug-in wants it.

A synth has to draw its engine in a `docs/ARCHITECTURE.md`, and so has a modulator. `synth_plugin`
and `modulator_plugin` check that it is there and that what it names exists.

Something new compiled in needs its terms in `ui/notices.cc` and a line in
`testing/about_checks.cc`, or `<Name>_about_test` fails.
JUCE's come from `rules_juce`.

## Releasing

[Releasing a plug-in](docs/RELEASE.md) covers the Mac and Linux downloads, and the certificates and
secrets it needs.
