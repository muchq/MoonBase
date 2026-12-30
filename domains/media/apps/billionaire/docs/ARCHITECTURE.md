# Inside Billionaire

Eight voices of four operators, which share their knobs and two LFOs.
[How the synths fit together](../../../libs/audio/docs/ARCHITECTURE.md) has the rest: the threads,
what each file is for, and where to start on a change.

```mermaid
flowchart TB
  notes["Note on"] -->|"picks a voice"| pitch
  subgraph synth["Synth, every sample"]
    controls["Controls<br/>smoothed knobs, algorithm and depths"]
    lfos["LFO 1 and LFO 2"]
    subgraph voice["Voice, for each of up to 8 notes"]
      pitch["Pitch<br/>note, glide, bend, Tune"]
      pitch -->|"× ratio"| fourth["Operator 4, and its Feedback<br/>× envelope × velocity × level"]
      pitch -->|"× ratio"| others["Operators 3, 2, then 1<br/>× envelope × velocity × level"]
      fourth -->|"modulates"| others
      fourth & others -->|"those heard"| sum(("+"))
      sum --> filter["Ladder or Notches, or neither"]
      pitch -->|"Key Track"| filter
      filter --> distortion["Distortion"]
      distortion --> room["High-pass, only with Clean Sub"]
      room --> pan["Place it<br/>Spread"]
      pan --> level["× Level"]
      others -->|"Clean Sub: operator 1"| level
      routes["Routes<br/>level × depth, added up"]
      routes -.->|Tune| pitch
      routes -.->|"Ratio, Fine, Level, Feedback"| fourth
      routes -.->|"Ratio, Fine, Level"| others
      routes -.->|"Cutoff, Resonance, Drive"| filter
      routes -.->|"Drive, Tone"| distortion
      routes -.->|Spread| pan
      routes -.->|Level| level
    end
    level --> mix(("+")) --> limit["Soft limit"]
  end
  controls --> voice
  lfos --> routes
  limit --> effects["Fx<br/>Delay, then Reverb"] --> out["Left and right"]
```

It is nearly all in [`synth.cc`](../synth.cc). `Synth` owns the voices, the LFOs and the mix,
`Controls` smooths the knobs for every voice, and `Voice` is one note. The waves are in
[`waves.cc`](../waves.cc). `Fx` is in [`fx.h`](../../../libs/audio/plugin/fx.h): see
[the effects](../../../libs/audio/docs/ARCHITECTURE.md#the-effects).

What to know before changing it:

- **Mono and Legato choose voices their own way**, in `Synth::NoteOn`. A strike cuts whatever sounds
  and starts a voice afresh, so that every strike is the same:
  [`OneVoiceTest.AStrikeIsTheSameWithEveryVoiceBusy`](../synth_test.cc). Only a tied note in Legato,
  or going back to a key still down, slides the voice that is there. The mode changes as a block
  starts, in `Synth::Follow`.
- **Operators run from the last to the first**, and each only modulates those before it, so none
  waits a sample for another. A new algorithm has to keep to that, and goes at the end of
  `kAlgorithms`, in [`patch.h`](../patch.h).
- **The algorithm is numbers, not branches.** Who modulates whom, who is heard and which wave each
  plays are weights in `Controls`, smoothed like any knob:
  [`WaveTest.SwitchingTheAlgorithmDoesNotClick`](../synth_test.cc). `Controls::Follow` treats all of
  `Values` as an array of floats, so every field there has to be one.
- **Modulation is held back** where it would reach past what the sample rate can hold: `Reach`. It
  counts on the order above, and
  [`WaveTest.DeepModulationHighUpDoesNotAlias`](../synth_test.cc) guards it. A brighter wave comes
  from `Waves` with only as many partials as fit.
- **`Waves` are worked out once**, which takes a few milliseconds. `Synth::Prepare` asks for them
  first, so that the audio callback never has to.
- **One path does for both sides** until Spread puts the notches in different places. Then each
  `Side` has notches, a distortion and a high-pass of its own. The ladder is always shared.
- **Clean Sub sends operator 1 round** everything from the filter to the placing, and the high-pass
  clears the lows of the rest to make way.
- **The envelopes aren't sources.** Each belongs to its operator, and only the LFOs can be routed. A
  voice is free once all that is heard has released, whatever its modulators are still doing, or once
  it has been cut.
- **An LFO can start with a note**, which is what Run is for. Both LFOs are still shared, so a new
  strike starts them for every note that sounds.
- **The scene draws the wave with sums of its own.** `Shape` repeats what the operators do, so a
  change to them is made twice:
  [`SynthTest.EveryAlgorithmPlaysAndDrawsWhatItIsNamed`](../synth_test.cc) compares the two. From the audio thread the scene gets only `Light`, the newest note's envelopes, in
  [`scene.h`](../scene.h).
- **A new route** also has to move the sound in
  [`SynthTest.EitherLfoMovesEachControlItIsRoutedTo`](../synth_test.cc), which goes through all of
  `kRoutes`.
- **A new wave** goes at the end of both `Wave` and `kWaves`, in `patch.h`, with its partials in
  `waves.cc`. The picker and its sketch follow from those.
