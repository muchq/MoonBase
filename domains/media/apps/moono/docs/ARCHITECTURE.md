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
  end
  routes["Routes<br/>level × depth, added up"]
  lfo & first & second --> routes
  first --> loudness
  routes -.->|Tune| keys
  routes -.->|"Pulse Width"| oscillator
  routes -.->|"Sub Level"| sub
  routes -.->|"Cutoff, Resonance"| filter
  routes -.->|Level| loudness
  clamp --> out["Both sides"]
```

It is all in `Voice::Next`, in [`voice.cc`](../voice.cc), in the order it is drawn.

- **Held notes** are a stack, [`note_stack.h`](../../../libs/audio/dsp/note_stack.h). Letting go of
  the newest returns to the one before. Notes that overlap share one run of the envelopes, unless
  Retrigger is on.
- **Routes join by adding.** Each control is its smoothed knob, plus every source's level times its
  depth: `moved` in the code. Envelope 1 also multiplies the loudness, routed or not.
- **The LFO never stops**, so a note comes in wherever it has got to. With Sync on, `Follow` sets it
  by the song as each block starts.
- **From silence, knobs jump.** `snap_controls_` skips the smoothing, as nobody can hear it.
- **A note cut off fades** for 2 ms under the new one: `Fade`.
- **The scene** gets the LFO's phase, for the moon. It works out the rest from the parameters, in
  [`space.h`](../../../libs/audio/ui/space.h).

Only Moono has [`sounds_test.cc`](../sounds_test.cc), which plays every built-in sound against a
recording: [`SoundsTest.EverySoundIsAsRecorded`](../sounds_test.cc). It fails for any change to the
sound, so the [README](../README.md#sound) says how to record it again when you mean one.
