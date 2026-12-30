# Inside Magpie

Eight voices that read one recording, and two effects after them.
[How the synths fit together](../../../libs/audio/docs/ARCHITECTURE.md) has the rest: the threads,
what each file is for, and where to start on a change.

```mermaid
flowchart TB
  file["A file"] --> deck
  project["Project or preset"] <-->|"the file itself"| presets["Presets"]
  subgraph message["Message thread, or the host's"]
    deck["Deck"] -->|Attach| presets
    presets -->|OnAttachment| decode["Decode<br/>and turn up"] --> recording["Recording<br/>and at half the rate, and half that..."]
  end
  recording --> handoff[("Handoff")]
  notes["Note on"] -->|"picks a voice"| read
  subgraph synth["Synth, every sample"]
    subgraph voice["Voice, for each of up to 8 notes"]
      read["Read<br/>Start, End, Loop"] --> filter["Filter"] --> drive["Drive"] --> loudness["× Envelope<br/>× Level × velocity"]
      routes["Routes<br/>level × depth, added up"]
      routes -.->|Tune| read
      routes -.->|"Cutoff, Resonance"| filter
      routes -.->|Level| loudness
    end
    loudness --> mix(("+")) --> echo["Echo"] --> reverb["Reverb"] --> limit["Soft limit"]
  end
  handoff --> read
  limit --> out["Left and right"]
```

## A recording

- **`Decode`**, in [`files.h`](../files.h), reads WAV and AIFF. It is ours because JUCE's readers
  come with its sound devices, which would have the plug-in need ALSA. It takes files from anywhere,
  so any damage has to be harmless: [`FilesTest.NoDamageIsTooMuch`](../files_test.cc). `testdata` has
  files by FFmpeg, to check it by another's reading of the formats.
- **`Recording`**, in [`recording.h`](../recording.h), can be read at any speed. Faster than twice, it
  reads a copy at half the rate, or half that, and so on. What would be too high to play is left out:
  [`RecordingTest.WhatIsTooHighToPlayThatFastIsLeftOut`](../recording_test.cc). It never changes, so
  threads can share it.
- **`Deck`**, in [`deck.h`](../deck.h), follows what is attached to the sound, on whatever thread that
  changes. The attachment is `Presets`' own, so any plug-in could have one: see
  [`presets.h`](../../../libs/audio/presets/presets.h). `kOfTheRecording`, in [`patch.h`](../patch.h),
  are the settings that stay with it.
- **`Handoff`**, in [`handoff.h`](../handoff.h), gets it to the audio thread, which never waits or
  frees for it: [`HandoffTest.TakingNeverFrees`](../handoff_test.cc). So a recording
  that was replaced stays in memory until the next is loaded.
- **One that can't be read is silence, and stays in the project**:
  [`ProcessorTest.WhatCannotBePlayedIsSilentAndKept`](../processor_test.cc).

## A voice

- **It reads both sides itself**, with a filter and a drive for each, in [`synth.cc`](../synth.cc).
- **A loop fades in what comes before it** over the last of it, so going back carries on:
  [`SynthTest.GoingRoundALoopDoesNotClick`](../synth_test.cc). It stays as long as the markers say.
- **A marker moved under a note** can leave it somewhere else at once. `seam_` bridges that before
  the filter, which would ring if it came after:
  [`SynthTest.MovingTheMarkersUnderANoteDoesNotClick`](../synth_test.cc).
- **Another recording drops every note**, as their places mean nothing in it:
  [`SynthTest.AnotherRecordingFadesOutTheNotesOfTheLast`](../synth_test.cc).

## The effects

[`effects.h`](../effects.h) adds an echo and then a reverb to the notes, which go through as they
are. Either costs nothing at 0, and hears nothing. Once the tail is over, from the last note or the
last turn of an effect, both are emptied, so that silence is silence:
[`SynthTest.EchoesOutliveTheNoteAndThenThereIsExactlyNothing`](../synth_test.cc).
