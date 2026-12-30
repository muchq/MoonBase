# Inside Polymoon

Eight voices that share their knobs and one LFO.
[How the synths fit together](../../../libs/audio/docs/ARCHITECTURE.md) has the rest: the threads,
what each file is for, and where to start on a change.

```mermaid
flowchart TB
  notes["Note on"] -->|"picks a voice"| pitch
  subgraph synth["Synth, every sample"]
    controls["Controls<br/>smoothed knobs and depths"]
    lfo["LFO"]
    wheel["Mod Wheel"]
    subgraph voice["Voice, for each of up to 8 notes"]
      pitch["Pitch<br/>note, glide, bend, Tune"]
      pitch --> first["Osc 1 × level<br/>up to 7 copies"] --> filter1["Filter"]
      pitch -->|Interval| second["Osc 2 × level<br/>up to 7 copies"] --> filter2["Filter"]
      pitch -->|"Key Track"| filter1 & filter2
      noise["Noise × level<br/>its own for each side"] --> filter1 & filter2
      filter1 & filter2 --> drive["Drive, one for the pair"]
      drive --> pan["Place each<br/>Spread, Stereo"]
      pan --> loudness["× Envelope 1<br/>× Level × velocity"]
      envelopes["Envelopes 1 and 2"]
      velocity["Velocity"]
      routes["Routes<br/>level × depth, added up"]
      envelopes --> loudness
      envelopes & velocity --> routes
      routes -.->|Tune| pitch
      routes -.->|"Osc 1 Level, Pulse Width"| first
      routes -.->|"Osc 2 Level, Interval, Pulse Width"| second
      routes -.->|"Noise Level"| noise
      routes -.->|"Cutoff, Resonance"| filter1 & filter2
      routes -.->|"Spread, Stereo"| pan
      routes -.->|Level| loudness
    end
    loudness --> mix(("+")) --> limit["Soft limit"]
  end
  controls --> voice
  lfo & wheel --> routes
  limit --> effects["Fx<br/>Delay, then Reverb"] --> out["Left and right"]
```

It is all in [`synth.cc`](../synth.cc), but for `Fx`, in [`fx.h`](../../../libs/audio/plugin/fx.h):
see [the effects](../../../libs/audio/docs/ARCHITECTURE.md#the-effects). [`synth.h`](../synth.h)
splits it in three:

- **`Synth`** owns the voices, the LFO and the mix. `Voices`, in
  [`voices.h`](../../../libs/audio/dsp/voices.h), picks which one plays a note: the note's own, then a
  free one, then the one released longest ago, then the one held longest.
- **`Controls`** smooths each knob and depth once a sample for all the voices, instead of eight
  times.
- **`Voice`** is one note. It adds what its own envelopes and velocity do to each control, and
  what the LFO and wheel they all share do:
  `moved` in the code.

What to know before changing it:

- **The two oscillators stay apart** until they are placed left and right, with a filter each. The
  drive turns both down alike, by how loud they will be together, so that it doesn't move either:
  `DrivePair`, in [`drive.h`](../../../libs/audio/dsp/drive.h).
- **Each key has noise of its own**, the same at every strike, so that repeats match and a chord's
  notes don't add up to one louder noise:
  [`NoiseTest.TheNotesOfAChordShareNone`](../synth_test.cc).
- **A voice taken over carries on** from where it is, so that it doesn't click:
  [`SynthTest.TakingOverAVoiceDoesNotClick`](../synth_test.cc). Only an idle one starts afresh,
  unless Retrigger is on. Then `Voice::Drop` empties it first, and fades the last sample it played
  under the new note:
  [`RetriggerTest.AKeyStruckAgainStartsAsIfFromSilence`](../synth_test.cc).
- **A chord goes through a soft limit** at the end, after `kHeadroom`, so eight loud notes still fit.
- **A new route** also has to move the sound in
  [`SynthTest.EveryControlCanBeRouted`](../synth_test.cc), which goes through all of `kRoutes`, from
  [`patch.h`](../patch.h).
- **The scene** gets the LFO's phase and which voices sound, for a moon each: `Moons`, in
  [`space.h`](../../../libs/audio/ui/space.h).
