# Audio

What the plug-ins share. [Moono](../../apps/moono/README.md) is the first to use it,
and [#1996](https://github.com/muchq/MoonBase/issues/1996) has what comes next.

- **`dsp`**: oscillator, low-pass, envelope, LFO, smoothing, and the stack of held
  keys. No allocation and no locks, so all of it can run on the audio thread.
- **`routing`**: what can move what, and how the depths add up. Each synth supplies
  its own tables of sources and controls.
- **`testing`**: what tests ask about a sound.

None of these use JUCE. Something moves in here when a second plug-in wants it.
