# Fullmoon

An FM synth for electric pianos, bells, plucks and basses: four sines that modulate
each other, eight notes at once, and few enough controls to see them all.

![A note on two stacks, with the LFO on two controls](docs/playing.png)

```sh
bazel test //domains/media/apps/fullmoon/...
bazel build --remote_download_outputs=toplevel //domains/media/apps/fullmoon:Fullmoon_vst3    # Linux
bazel build --remote_download_outputs=toplevel //domains/media/apps/fullmoon:Fullmoon_macos   # both macOS bundles
```

[Moono's README](../moono/README.md) says how to install a bundle and what the presets
do. Fullmoon's are in a folder of the same kind, named `Fullmoon`.

## Sound

An operator is a sine with a pitch, a level and an envelope. Some are heard. The rest
push the phase of another, which gives that one overtones.

- **Algorithm** is who modulates whom. "4>3>1, 2>1" reads: 4 modulates 3, which
  modulates 1, as does 2. Whatever ends a chain is heard.
- **Level** is how loud an operator is if it is heard, and how bright it makes the
  next one if not.
- **Ratio** is which harmonic of the note an operator plays, or 0.5 for the octave
  below, and **Fine** is added to it. Whole ratios sound like strings and pipes, and
  others like bells. A hair of Fine is a slow beat.
- **Each operator has its own envelope.** A modulator that decays faster than what it
  modulates is a sound that starts bright, as a struck or plucked one does.
- **Feedback** is operator 4 modulating itself, which turns its sine into a saw.
- **Velocity** turns down every operator, so a soft note is duller as well as quieter.
- **Spread** and **Glide** are [Polymoon's](../polymoon/README.md#sound).
- **The LFO** moves tune, feedback, the spread and every level. Drag it onto a knob.

Deep modulation of a high note would reach past what the sample rate can hold and fold
back as harsh, out-of-tune partials. So a voice holds modulation back as far as it has
to, and high notes are a little purer than low ones.

## Code

`patch.h` says what a sound is made of, with the table of algorithms, and `synth.h`
plays it. Neither has any JUCE. An algorithm is a set of weights that are smoothed like
any knob, so switching one under a held note doesn't click.

## Visual language

[Moono's](../moono/README.md#visual-language), by the light of a full moon. What it adds:

- ✓ **Each operator is a moon**, joined as the algorithm joins them, and the knobs of
  its card are its colour. It is as big as its level, which dragging it up or down
  sets, and shines as its envelope opens.
- ✓ **The mist is the wave** that the operators make at the levels they are set to.
- ✓ **What the player set is moonlight** rather than blue.
