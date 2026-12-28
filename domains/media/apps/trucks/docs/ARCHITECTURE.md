# Inside Trucks

Up to eight hits at once, each of three layers through a shell and a drive.
[How the synths fit together](../../../libs/audio/docs/ARCHITECTURE.md) has the rest: the threads,
what each file is for, and where to start on a change.

```mermaid
flowchart TB
  notes["Note on"] -->|"picks a voice"| voice
  subgraph synth["Synth"]
    controls["Controls<br/>smoothed knobs and depths"]
    lfo["LFO, or a copy for each hit"]
    subgraph voice["Voice, for each of up to 8 hits"]
      sources["Envelope and velocity"]
      routes["Routes<br/>level × depth, added up"]
      sources --> routes
      noise["Noise"] --> noiselevel["× its envelope × level"] --> noisefilter["Filter"]
      metal["Metal"] --> metallevel["× its envelope × level"] --> metalfilter["Filter"]
      boom["Boom<br/>a sine that drops"] --> boomlevel["× its envelope × level"]
      noisefilter & metalfilter & boomlevel --> sum(("+"))
      sum --> shell["Shell, mixed in"] --> drive["Drive"]
      drive --> level["× Level × velocity<br/>× Choke"]
    end
    level --> mix(("+")) --> limit["Soft limit"]
  end
  controls --> voice
  lfo --> routes
  limit --> out["Left and right"]
```

The routes reach nearly every box under them, so they aren't drawn: `kRoutes`, in
[`patch.h`](../patch.h), lists them.

[`synth.cc`](../synth.cc) puts it together from three parts that know nothing of each other:

- **[`burst.h`](../burst.h)** is an envelope that can strike again by itself. The fourth of them,
  `spare`, is the Envelope that can be routed.
- **[`sources.h`](../sources.h)** makes the noise and the metal.
- **[`shell.h`](../shell.h)** rings at the pitches of a drum, a plate, a bar or a can.

What to know before changing it:

- **The controls move 3,000 times a second**, not every sample, as working them out is slow.
  `Voice::Aim` adds up the knobs and routes into `Moves`, and the voice glides there in between:
  [`SynthTest.MovingAControlAddsNoBuzz`](../synth_test.cc). `Moves` and the `Values` in `Controls`
  are treated as arrays of floats, so every field in them has to be one.
- **A hit keeps its envelopes, metal, shell and Choke** as they were when it was struck:
  [`SynthTest.AHitKeepsWhatItWasStruckWith`](../synth_test.cc). The other knobs still move it.
- **A voice struck again rings on** under the new hit, so that it doesn't click. Only one from silence
  starts afresh.
- **It has to know how long it will ring.** `Length` and `Remaining` tell the host when it can stop,
  and allow for all that can lengthen a hit. Anything new that rings belongs in `Ringing`:
  [`SynthTest.LengthIsLongEnoughForWhateverMovesOrRings`](../synth_test.cc).
- **An LFO that starts with a hit is that hit's alone**, so the others keep theirs:
  [`SynthTest.ALfoThatStartsWithAHitIsThatHitsAlone`](../synth_test.cc). In Billionaire they share
  it.
- **One path does for both sides** until Width parts them. Then each `Side` has filters, a shell
  and a drive of its own.
- **The scene** gets only how long ago the newest hit was struck: `Played`, in
  [`ramps.h`](../ramps.h). It draws the envelopes with `LevelAt`, which has to agree with `Burst`:
  [`BurstTest.IsDrawnAsItSounds`](../burst_test.cc).
- **A new route** also has to change the sound in
  [`SynthTest.EverySourceMovesEveryControl`](../synth_test.cc), which goes through all of `kRoutes`.
- **Eight voices are a lot of work**, so time a change to them with
  [`synth_speed.cc`](../synth_speed.cc).
