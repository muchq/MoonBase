# Audio

What [Moono](../../apps/moono/README.md), [Polymoon](../../apps/polymoon/README.md),
[Billionaire](../../apps/billionaire/README.md) and [Moonroof](../../apps/moonroof/README.md)
share. [#1996](https://github.com/muchq/MoonBase/issues/1996) has what comes next.

- **`dsp`**: oscillator, unison, a clean filter, a saturating one and moving notches,
  drive, distortion, envelope, LFO, limiter, smoothing, panning, the stack of held
  keys, and which voice plays each note of a chord. No locks, and no allocation but in
  `Prepare`, so the rest can run on the audio thread.
- **`routing`**: what can move what, and how the depths add up. Each synth supplies
  its own tables of sources and controls. The depths are shared by every voice, and
  a voice brings the levels of its own sources.
- **`presets`**: a plug-in's built-in sounds and the player's own, a file each, and
  which one a project came from. Uses JUCE.
- **`plugin`**: `Instrument`, the side of a synth that faces the host and knows where
  its song is, `Effect`, the same for what changes a sound, and parameters
  that read well, including one for every route. Uses JUCE.
- **`ui`**: the editor. Knobs with their route marks, pickers, dropdowns, cards,
  source handles to drag, the preset bar, and the look they share. `ui:space` adds
  the sky by day and by night, for the plug-ins that wear it. Uses JUCE.
- **`testing`**: what tests ask about a sound, and checks every plug-in has to pass.

## Making a synth

`example` is the smallest whole one. It has three parts:

1. A processor derived from `Instrument`, which fills in notes and rendering, in
   stereo if it wants.
2. An editor derived from `audio::Editor`, which brings its picture, a colour for
   each source, and rows of controls. Its backdrop says which theme it wears.
3. `synth_plugin` from `synth.bzl`, which builds `<name>_vst3` and `<name>_macos`,
   and runs the checks: notes on their sample, state that survives a session, no
   allocation while playing, sound that stays in range, controls for every
   parameter, readable text on the grid, and private symbols.

## Making an effect

[Moonroof](../../apps/moonroof/README.md) is one. It is the same, but for two parts:

1. Its processor derives from `Effect`, which fills in the sound and says how late it
   comes out. `Effect` tells the host, and gives it a bypass that is just as late.
2. `effect_plugin` from `effect.bzl` runs checks of its own in place of the notes:
   a bypass that lines up, the same sound for any block size, and silence for silence.

## Both

Tests of what only one plug-in does stay with it, linked with `<name>_processor`.

Every library here is built with `-fvisibility=hidden`, because plug-ins share a
host. Something moves in here when a second plug-in wants it.
