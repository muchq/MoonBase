# Inside Moonquake

One kick at a time, worked out from how long ago it was struck.
[How the synths fit together](../../../libs/audio/docs/ARCHITECTURE.md) has the rest: the threads,
what each file is for, and where to start on a change.

```mermaid
flowchart TB
  strike["Note on"] -->|"note, velocity, and<br/>a copy of the knobs"| kick
  subgraph kick["Kick, every sample"]
    pitch["Pitch<br/>Tune, Drop, Tail, Key Track"] -->|"× bend"| body["Sine and Harmonics"]
    body --> swing["× Attack, Dip, Hold, Decay<br/>× velocity"]
    swing --> sum(("+"))
    click["Click<br/>× its decay × velocity"] --> sum
    sum --> drive["Drive"]
    drive --> over(("+"))
    tail["What is left of the last hit"] --> over
  end
  over --> level["× Level"] --> out["Out"]
```

It is all in [`kick.cc`](../kick.cc), and [`kick.h`](../kick.h) has `Patch` too. The
parameter IDs are in [`parameters.h`](../parameters.h).

What to know before changing it:

- **A hit keeps the knobs it was struck with.** Only Level moves during one:
  [`KickPluginTest.AHitKeepsTheSoundItWasStruckWith`](../processor_test.cc). So no other knob needs
  smoothing.
- **A hit plays out in full**, whatever the key does. The next one takes over, and what was sounding
  fades under it, only into the room that the new hit leaves. So the two never clip, without a
  limit at the end.
- **The sound and the picture share their sums.** `Hertz` and `Loudness` say what a hit does at any
  moment, for the curves. The scope plays the trace with a `Kick` of its own, in
  [`scope.cc`](../scope.cc), and [`ScopeTest.TheTraceIsTheSamplesTheHostGets`](../editor_test.cc)
  compares the two. So a change to the kick needs nothing more to be drawn.
- **A corner of the curves has no formula.** `Scope::Bring` tries settings of a knob until the
  corner is under the mouse. So a new corner needs its `Place` and what it is `MovedBy`, and no sums
  that go the other way.
- **With no Dip Time there is no dip**, whatever its other knobs say, so older projects sound the same:
  [`KickPluginTest.AnOlderSessionOpensAsItSounded`](../processor_test.cc).
- **Nothing can be routed.** It has no LFO, and its envelopes only do what they are for.
- **A new knob** is a row in `kDials` in `parameters.h`, besides its field in `Patch` and its
  place in `CreateParameters`, with a version above the last. `PatchReader` reads all of `kDials`.
