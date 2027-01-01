# Inside MultiEnvelope

Four envelopes and four LFOs, played by the same keys, that go out as signals and as MIDI.
[How the synths fit together](../../../libs/audio/docs/ARCHITECTURE.md) has the rest: the threads,
what each file is for, and where to start on a change.

```mermaid
flowchart TB
  notes["Notes"] --> bank
  song["The song's place"] --> bank
  knobs["Parameters"] -->|"PatchReader"| bank
  drawn["Drawn<br/>shapes by hand, attached to the sound"] -->|"Take"| bank
  subgraph bank["Bank, each sample"]
    envelopes["4 × Envelope<br/>an ADSR or a drawn Shape"]
    lfos["4 × Lfo<br/>audio::Lfo, sine, Chaos or a drawn Shape"]
    amounts["× Amount, and turned over or made one way"]
    envelopes --> amounts
    lfos --> amounts
  end
  amounts --> outputs["8 outputs, a channel each"]
  amounts --> sender["Sender<br/>a change each millisecond at most"] --> midi["MIDI controllers"]
  amounts --> playing["Playing"] --> scene["Scene"]
  scene -->|"Set"| drawn
```

[`processor.cc`](../processor.cc) joins these to `Instrument` in
[`instrument.h`](../../../libs/audio/plugin/instrument.h), which gives it the outputs after its
silent pair and sends its MIDI. All but `drawn.h` are without JUCE, and each builds only on
those before it here:

- **[`shape.h`](../shape.h)** is a curve through up to 48 points, each with a bend to the next.
  Every way to change a `Shape` leaves it one, so nothing that plays it checks.
- **[`envelope.h`](../envelope.h)** plays a `Shape` once for a note. An ADSR is only the `Shape`
  that `ShapeOf` makes of it.
- **[`lfo.h`](../lfo.h)** wraps the `Lfo` the synths share and adds a sine, a drawn cycle and
  **[`chaos.h`](../chaos.h)**.
- **[`bank.h`](../bank.h)** holds all eight, the keys that are down, and where the song was.
- **[`sender.h`](../sender.h)** turns levels into controller changes.
- **[`drawn.h`](../drawn.h)** keeps the drawn shapes, as text that `Presets` attaches to the sound.

What to know before changing it:

- **A struck envelope only carries on from its level if the shape starts where it rests.** A
  pluck that starts at the top would otherwise skip itself:
  [`EnvelopeTest.AShapeThatStartsAwayFromItsRestAlwaysStartsAtItsStart`](../envelope_test.cc).
- **A release joins the rest of the shape** over as long as that lasts, from wherever the level
  was: [`EnvelopeTest.AKeyLetGoEarlyStartsTheRestFromWhereItIs`](../envelope_test.cc).
- **A synced LFO is where the song says**, whatever the blocks:
  [`ModulatorTest.ASyncedLfoFollowsTheSong`](../processor_test.cc). `Chaos` has no place to work
  out, so `Rewind` starts it again when the song jumps:
  [`BankTest.ChaosInTimePlaysTheSameFromTheSamePlaceInTheSong`](../bank_test.cc).
- **`Chaos` is stepped by how far the LFO has turned**, not by samples, so it is the same at any
  rate: [`ChaosTest.MovesAsFarInOneLongStepAsInManyShort`](../chaos_test.cc).
- **The drawn shapes are no parameters.** The editor calls `Set`, which attaches new text, and
  `Presets` hands that back to `Drawn` on whatever thread. The audio thread only ever tries the
  lock, in `Take`. Text from a project can be anything, and `Read` makes shapes of it:
  [`ShapesAsText.AnyTextIsShapes`](../drawn_test.cc).
- **A built-in sound can't carry a shape**, so none of them plays one:
  [`ModulatorTest.NoBuiltInSoundPlaysADrawnShape`](../processor_test.cc). A preset of the
  player's always does, even before anything is drawn: `Drawn` gives `Presets` the shapes that
  nothing attached stands for.
- **A double click is two clicks first**, and each of those adds a point or moves the hold. So
  the scene keeps the shape as the first click found it:
  [`SceneTest.ADoubleClickLeavesTheHoldWhereItWas`](../editor_test.cc).
- **A block sends 200 changes at most**, which fit in the MIDI buffer a plug-in format gives it
  without allocating. `Sender` forgets what it had no room for, so that goes in the next block:
  [`SenderTest.WhatABlockHasNoRoomForGoesInTheNext`](../sender_test.cc).
- **Bypassed, it plays on**, so a key that comes up is let go, and sends where everything rests:
  [`ModulatorTest.BypassedItSendsEverythingToRestAndPlaysOn`](../processor_test.cc). That is
  `Rest`, and not nothing: an envelope turned over rests at the top, and a drawn one where it ends.
- **Bypassed, the two ways out disagree, on purpose.** A controller is sent where it rests, and a
  signal is silent. For an envelope set to Down that is 127 and 0:
  [`ModulatorTest.BypassedAnEnvelopeThatRestsHighIsSentThere`](../processor_test.cc) and
  [`ModulatorTest.BypassedASignalIsSilentEvenWhereItRestsHigh`](../processor_test.cc).
  - A controller has no value for nothing, and what receives it keeps the last one. Where it
    rests leaves that alone.
  - Silence is what a signal says when it moves nothing. Studio adds a signal to what it moves,
    so 0 is the parameter as the player set it. A host that bypasses by not running the plug-in
    leaves silence too, so nothing else could hold everywhere.
  - The cost is that what a signal resting at 1 moves jumps as the bypass goes on and off.
  - To hold a signal where it rests instead, `Instrument::processBlockBypassed` would clear the
    sound only, and `RenderMore` would write `Rest`. Every instrument with more outputs would
    then have to silence its own, and a host that doesn't run the plug-in would still jump.
- **An LFO that plays once waits at the end of a cycle** for its first note, where the note will
  leave it: [`LfoTest.OnceWaitsForANoteWhereACycleEnds`](../lfo_test.cc).
- **A note that starts a cycle is eased into**, as a step in a shape is, whatever the wave:
  [`LfoTest.ANoteNeverMakesAStep`](../lfo_test.cc).
- **A reset can come anywhere in a block**, with all sound off. The bank keeps the song, so its
  LFOs stay in time: [`BankTest.SilencedInTheMiddleOfABlockAnLfoKeepsItsTime`](../bank_test.cc).
- **A controller is one parameter from 0 to 119**, not a list of 120, so that a knob can set it.
  The eight above that are orders to a synth, such as to let go of every note.
- **The scene** reads `Playing`, which the audio thread writes as it plays, and the parameters.
  An ADSR is drawn with a third of the width to each time, in `Shown`, so its corners can be
  dragged however long the times are: [`scene.h`](../scene.h).
