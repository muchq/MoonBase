# Inside Moono

One voice, for whichever held note is newest.
[How the synths fit together](../../../libs/audio/docs/ARCHITECTURE.md) has the rest: the threads,
what each file is for, and where to start on a change.

```mermaid
flowchart TB
  subgraph voice["Voice, every sample"]
    keys["Held notes<br/>glide, bend, Tune"] -->|pitch| oscillator["Oscillator<br/>up to 7 copies"]
    keys -->|"1 or 2 octaves down"| sub["Sub"]
    oscillator --> mix(("+"))
    sub -->|"Sub Level"| mix
    noise["Noise"] -->|"Noise Level"| mix
    mix --> filter["Filter"]
    filter --> drive["Drive"]
    drive --> loudness["× Envelope 1<br/>× Level × velocity"]
    loudness --> clamp["Within ±1"]
    keys -->|"Key Track"| filter
  end
  subgraph sources["What can move a control"]
    lfo["LFO"]
    first["Envelope 1"]
    second["Envelope 2"]
    hands["Velocity<br/>Mod Wheel"]
  end
  routes["Routes<br/>level × depth, added up"]
  lfo & first & second & hands --> routes
  first --> loudness
  routes -.->|Tune| keys
  routes -.->|"Pulse Width"| oscillator
  routes -.->|"Sub Level"| sub
  routes -.->|"Noise Level"| noise
  routes -.->|"Cutoff, Resonance"| filter
  routes -.->|Level| loudness
  clamp --> both["Both sides"] --> effects["Fx<br/>Delay, then Reverb"] --> out["Left and right"]
```

It is all in `Voice::Next`, in [`voice.cc`](../voice.cc), in the order it is drawn, but for `Fx`, in
[`fx.h`](../../../libs/audio/plugin/fx.h): see [the effects](../../../libs/audio/docs/ARCHITECTURE.md#the-effects).

- **Held notes** are a stack, [`note_stack.h`](../../../libs/audio/dsp/note_stack.h). Letting go of
  the newest returns to the one before. Notes that overlap share one run of the envelopes, unless
  Retrigger is on.
- **Routes join by adding.** Each control in `kRoutes`, from [`patch.h`](../patch.h), is its smoothed
  knob plus every source's level times its depth: `moved` in the code. Tune adds up in semitones,
  Cutoff in octaves and Level in dB. Envelope 1 also multiplies the loudness, routed or not.
- **The LFO never stops**, so a note comes in wherever it has got to. With Sync on it keeps the
  song's tempo, and while the song plays, `Follow` also sets its place as each block starts.
- **Velocity and the wheel are smoothed**, so that a legato note or a jump of the wheel doesn't click.
- **A note from silence starts afresh**, and with Retrigger on, so does every other. The envelopes,
  oscillators, noise, filter and drive reset, and `snap_controls_` skips the smoothing. What Retrigger
  cuts off fades for 2 ms under the new note: `Fade`.
- **The scene** gets the LFO's phase, for the moon. It works out the rest from the parameters, in
  [`space.h`](../../../libs/audio/ui/space.h).

Any change you could hear fails [`SoundsTest.EverySoundIsAsRecorded`](../sounds_test.cc), which only
Moono has. The [README](../README.md#sound) says how to record it again when you mean one.
