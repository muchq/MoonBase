# Audio

What the plug-ins share. [Moono](../../apps/moono/README.md) is the first to use it,
and [#1996](https://github.com/muchq/MoonBase/issues/1996) has what comes next.

- **`dsp`**: oscillator, low-pass, envelope, LFO, smoothing, and the stack of held
  keys. No allocation and no locks, so all of it can run on the audio thread.
- **`routing`**: what can move what, and how the depths add up. Each synth supplies
  its own tables of sources and controls.
- **`presets`**: a plug-in's built-in sounds and the player's own, a file each, and
  which one a project came from. Uses JUCE.
- **`plugin`**: `Instrument`, the side of a synth that faces the host, and parameters
  that read well, including one for every route. Uses JUCE.
- **`testing`**: what tests ask about a sound.

To make a synth, derive from `Instrument` and fill in its notes and rendering.
`instrument_test.cc` has the smallest one there is.

Every library here is built with `-fvisibility=hidden`, because plug-ins share a
host. Moono's `macos_test` checks the finished bundles. Something moves in here when a second plug-in wants it.
