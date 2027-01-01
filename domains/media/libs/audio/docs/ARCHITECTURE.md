# How the synths fit together

For changing a synth without reading all of it first. Every synth has the shape below. Its own
page draws what happens inside the engine: [Moono](../../../apps/moono/docs/ARCHITECTURE.md),
[Polymoon](../../../apps/polymoon/docs/ARCHITECTURE.md),
[Billionaire](../../../apps/billionaire/docs/ARCHITECTURE.md),
[Moonquake](../../../apps/moonquake/docs/ARCHITECTURE.md),
[Trucks](../../../apps/trucks/docs/ARCHITECTURE.md),
[Magpie](../../../apps/magpie/docs/ARCHITECTURE.md). The smallest is
[Example](../example/docs/ARCHITECTURE.md), to copy from.

```mermaid
flowchart TB
  subgraph host["Host"]
    midi["MIDI and song position"]
    automation["Automation"]
    speakers["Audio out"]
    project["Saved project"]
  end
  subgraph audio["Audio thread"]
    instrument["Instrument<br/>splits each block at its notes"]
    reader["PatchReader<br/>reads the knobs once a block"]
    engine["Engine<br/>makes every sample"]
  end
  subgraph shared["Atomics"]
    parameters[("Parameters")]
    picture[("What is sounding,<br/>such as the LFO phase")]
  end
  subgraph message["Message thread"]
    controls["Editor<br/>knobs, pickers, routes"]
    scene["Scene<br/>looks 30 times a second"]
    presets["Presets<br/>files and projects"]
  end
  midi --> instrument
  instrument -->|"notes, bend, wheel, song"| engine
  engine --> speakers
  automation --> parameters
  controls <--> parameters
  presets <--> parameters
  parameters --> reader
  reader -->|"Patch"| engine
  engine --> picture
  picture --> scene
  scene <--> parameters
  project <--> presets
```

In every synth two things cross between the threads, both as atomics: parameter values, and what is
sounding, for the scene to draw and to tell the host how long a drum or an echo will ring. In Magpie
a third does, a recording, by an atomic pointer. A host may save or open a project on a thread of
its own, so `Presets` has a lock. The audio thread never takes it.

## What each piece does

In a synth's own folder. Moono's are linked here, and the others match, except that
Moonquake has no `patch.h`.

| Piece | Does | Must not |
|---|---|---|
| Engine: [`voice.h`](../../../apps/moono/voice.h) and [`voice.cc`](../../../apps/moono/voice.cc), or `synth` where there are several voices, or Moonquake's `kick` | All the sound: notes in, samples out | Use JUCE, allocate or lock |
| [`patch.h`](../../../apps/moono/patch.h) | `Patch`, which is every setting in the engine's units, the parameter IDs, and `kSources` and `kRoutes`, which say what can move what | Use JUCE |
| [`parameters.cc`](../../../apps/moono/parameters.cc) | Names, ranges and units, and reading them into a `Patch` | Look parameters up by ID while playing |
| [`processor.cc`](../../../apps/moono/processor.cc) | Joins the engine to `Instrument` | Make sound of its own |
| [`editor.cc`](../../../apps/moono/editor.cc) | Which controls there are, and in what rows | Reach into the engine |
| [`factory_sounds.cc`](../../../apps/moono/factory_sounds.cc) | The built-in sounds, as differences from the defaults | |
| [`chances.cc`](../../../apps/moono/chances.cc) | Where the dice may move each control | Leave a control out |

Shared, in [`libs/audio`](../README.md):

| Piece | Does |
|---|---|
| [`instrument.h`](../plugin/instrument.h) | The host's side: blocks, MIDI and bypass |
| [`plugin.h`](../plugin/plugin.h) | What a synth and an effect have in common: parameters, presets and saved state |
| [`routing.h`](../routing/routing.h) | Adds up what the sources do to each control |
| [`depths.h`](../plugin/depths.h) | Makes a parameter for every pair of source and control, from the tables |
| [`fx.h`](../plugin/fx.h) | The delay and reverb after the engine, with their parameters |
| [`presets.h`](../presets/presets.h) | The built-in sounds, the player's files, which one a project came from, and a file attached to the sound |
| [`randomize.h`](../presets/randomize.h) | Rolls a new sound from a synth's chances |
| [`editor.h`](../ui/editor.h) and [`controls.h`](../ui/controls.h) | The window, its controls, and dragging a source onto a knob |
| [`look.h`](../ui/look.h) and [`space.h`](../ui/space.h) | Colours and type, and the pictures that open editors share |

## One note

1. The host calls `processBlock` in [`instrument.cc`](../plugin/instrument.cc) with a block of
   audio to fill and its MIDI.
2. `AskForTheSong` notes the tempo and position, and `StartBlock` reads every parameter into a
   `Patch`.
3. It renders up to the note's sample, calls `NoteOn`, and renders on. So a note starts on its
   sample, however long the block.
4. The engine makes each sample from the `Patch`. This is the part that each synth's page draws.
5. The processor stores what the scene needs, and the host has its audio.

## One knob turn

1. The mouse moves a `Knob`, whose `SliderParameterAttachment` sets the parameter and tells the
   host, which can record it.
2. The next block's `StartBlock` reads the new value.
3. Where a jump would click, the engine moves to it over about 20 ms. A drum instead keeps some
   knobs as they were when it was struck, until the next hit.

Automation joins at the parameter. The knob follows it, and the engine can't tell the difference.
Dragging a source onto a knob is the same again: each route's depth is a parameter too.

## On its own

A synth is also an app, where [`player.h`](../app/player.h) does what a host would: it opens a sound
output, passes on what every MIDI input sends, and keeps the sound and the settings in a file.
[`face.h`](../app/face.h) puts the same editor over a piano. The synth can't tell, but for the name
of its format in About.

- **It never opens a sound input**, or macOS would ask about the microphone:
  [`AppTest.NeverOpensAnInput`](../testing/app_checks.cc).
- **A keyboard that is unplugged leaves nothing held, and the rest play on**:
  [`AppTest.UnpluggingAKeyboardLetsGoOfItsKeysAndItsPedal`](../testing/app_checks.cc) and
  [`AppTest.LosingAKeyboardLeavesWhatTheRestHold`](../testing/app_checks.cc).
- **Its bundle ID is its plug-in's with `.app` after it**, so that macOS keeps the two apart:
  [`MacosTest.AnAppIsApartFromItsPlugIn`](../testing/macos_checks.cc).

## Rules to know first

- **The audio callback never allocates.**
  [`RealtimeTest.TheAudioCallbackNeverAllocates`](../testing/realtime_checks.cc) counts. Nor may
  it lock, and no test looks for that.
- **Saved IDs never change.** Projects and automation are stored against them. Each synth lists its
  own, as Moono does in
  [`ProcessorTest.ParameterIdsAreStable`](../../../apps/moono/processor_test.cc).
- **A parameter added later has a later version**, or an Audio Unit renumbers the rest:
  [`ProcessorTest.LaterParametersHaveLaterVersions`](../../../apps/moono/processor_test.cc).
  Trucks and Magpie have added none yet, so the first to do so brings the test.
- **Choices are only added at the end**, as projects store their place in the list. A longer
  list still shifts a VST3's automation of it, which is a fraction of the list.
- **Every parameter has a control**:
  [`EditorTest.EveryParameterHasAControl`](../testing/editor_checks.cc).
- **Every parameter is in the synth's chances**, if only as one the dice leave alone:
  [`RandomizeTest.EveryParameterIsInOneOfTheLists`](../testing/randomize_checks.cc).
- **Any settings stay finite and within ±1**:
  [`PluginTest.AnySettingsStayFiniteAndBounded`](../testing/plugin_checks.cc).
- **A synth's name and `plugin_code` never change.** Its projects and presets are filed under the
  name, and hosts find it by the code. Only Moono's name has a test,
  [`ProcessorTest.IsAnInstrument`](../../../apps/moono/processor_test.cc).

## Where to start

**A new route destination**, for a control that is already there:

1. `patch.h`: a field in `Depths`, and a row in `kRoutes` with an ID for each source and a new
   version, one above the highest in `LaterParametersHaveLaterVersions`.
2. `parameters.cc`: its unit in `DepthUnit`, unless it is a percentage.
3. The engine: add `moved(&Depths::...)` where it uses the control, and hold the sum to the
   control's range.
4. `editor.cc`: only if the depth is in octaves, which `ViewsOf` has to be told.
5. Tests: the new IDs and version in `processor_test.cc`, and that the sound moves in the engine's
   own test. Moono's [`sounds_test.cc`](../../../apps/moono/sounds_test.cc) also routes everything,
   so [record it again](../../../apps/moono/README.md#sound).
6. The synth's page and README: they say what can be routed.

The parameters, their reading, the marks beside the knob and the dice's use of it all come from the row.

**A new source**, such as aftertouch. A knob has room for five marks, and Moono and Polymoon use them
all, so a sixth there needs another way to show them first.

1. `patch.h`: a `Source` with a new version, its place in `kSources`, its own `Depths` in `Patch`, and
   an ID and a starting depth in each row of `kRoutes`.
2. The engine: its level in what `moved` adds up, smoothed if a jump would click. If it comes from
   MIDI, [`instrument.cc`](../plugin/instrument.cc) passes it on, as with `Wheel`.
3. [`controls.cc`](../ui/controls.cc): a mark of its own. [`space.cc`](../ui/space.cc): a colour.
4. `editor.cc`: a handle to drag.
5. `chances.cc`: whether the dice may use it.
6. Tests and pages: as for a route.

**A new control:**

1. `patch.h`: a field in `Patch`, and an ID.
2. `parameters.cc`: add it in `CreateParameters`, with a new version, and in `PatchReader`. That is
   declared in [`parameters.h`](../../../apps/moono/parameters.h), where a knob makes `controls_`
   one longer and a choice is a `Value` of its own.
3. The engine: use it. If a jump would click, smooth it: in Moono with a `Smoothed` beside the rest
   in `voice.h`, and where there is a `synth.h` with a field in its
   `Controls`, like [Polymoon's](../../../apps/polymoon/synth.h).
4. `editor.cc`: a knob or a picker in one of the rows.
5. `chances.cc`: where the dice may move it, or that they may not.
6. Tests and pages: as for a route.

**A new wave**, for Moono or Polymoon.
The others have waves of their own.

1. [`oscillator.h`](../dsp/oscillator.h): add it to the end of `Wave`.
   [`oscillator.cc`](../dsp/oscillator.cc): its shape in `WaveShape`, and in `Next` a `Step` for
   each jump, to keep it from aliasing.
2. `parameters.cc`: the end of each list that offers it. Moono and Polymoon read a choice as its
   place in `Wave`, and the next place is `kSine`, which only the sub offers. So give the list a
   table first, as `kSubWaves` is for the sub.
3. `editor.cc`: a sketch of it, from `Cycles`.

**The effects**, for a synth that hasn't got them. `Fx` follows the engine, and its row is the last
in the window:

1. `parameters.cc`: `AddFx` at the end of `CreateParameters`, with a new version.
2. `processor.cc`: an `Fx`, which gets each block after the engine, and whose `Tail` adds to the
   release.
3. `editor.cc`: `AddFx` after the last row, with how many of four columns the delay gets if two would
   leave a gap that lines up with none above, as in Billionaire.
4. `chances.cc`: `WithFx` round what the dice leave alone.
5. Tests and pages: as for a route. `FxTest` and `FoldTest`, in [`testing`](../testing), start to run
   by themselves.

## The effects

[`effects.cc`](../dsp/effects.cc) has the sound of `Fx`, with no JUCE in it.

- **Off costs nothing** and changes no sample:
  [`EffectsTest.OffTheyLeaveEverySampleAlone`](../dsp/effects_test.cc).
- **Each fades in and out**, in what goes into it as well as what comes out, so a switch doesn't click
  even in its echoes. Once out it stops, and starts empty the next time.
- **Both sides stay within ±1**, as an engine's do, since echoes add up. So with either on, what is
  over 0.7 is bent in under it.
- **One folding row**: [`presets.h`](../presets/presets.h) keeps whether it is open with the project,
  and the window grows to hold it.

## The build

`synth_plugin` in [`synth.bzl`](../synth.bzl) declares a synth and the checks that all of them
share. Most are in [`plugin.bzl`](../plugin.bzl), which effects use too, as does
[`modulator.bzl`](../modulator.bzl) for a plug-in that moves others. It passes the sources to
`juce_plugin`, from
[rules_juce](https://github.com/muchq/rules_juce), whose wrappers find the synth through
`createPluginFilter` and make a VST3 and an Audio Unit. [`app.bzl`](../app.bzl) makes the app.

`<name>_macos` builds all three for Apple silicon from any host: the transition in
[`macos.bzl`](../macos.bzl) switches to the LLVM toolchain's macOS platform. So a pull request
tested on Linux still checks the Mac bundles, in
[`MacosTest.EveryBundleNeedsMacos26`](../testing/macos_checks.cc) and beside it. It can't open them.

## Keeping this true

[`page.h`](../testing/page.h) says what is checked: the files, headings, tests and code that a page
names. It can't check that what the page says about them is right.
