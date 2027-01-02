# Music workstation

The plan for [#2020](https://github.com/muchq/MoonBase/issues/2020): record, arrange and mix
notes and audio through plug-ins, on Linux and macOS.

## What for

**For people who have our synths and no DAW, or a DAW that is slow to start a song in.** They
open it, a synth is already on a track, and what they play can be kept, arranged and exported.
Live, Bitwig and Reaper win on breadth, so anything that doesn't shorten the way from an idea to
a file waits.

Later it should also suit **mastering** and **jamming**. Neither gets a phase yet, but both rule
things out: the engine can't assume a sample rate, a block size or that the song is playing, and a
track's clips can't exist only on the timeline.

It also plays every plug-in here in a host on each pull request, not only at release.

## Decisions

The purpose, the engine, surviving a crash, the project format and the name are settled. The rest are
proposals.

| Question | Proposal | Why |
|---|---|---|
| Engine | Our own, on JUCE, as a library that other projects can use | Tracktion Engine is GPL or paid, and [our licensing](../apps/moono/README.md#licensing) excludes GPL. JUCE already loads plug-ins, lists them and opens audio devices |
| A plug-in that crashes in a scan | Each is opened in a process of its own | One bad plug-in would otherwise stop the app from starting |
| A plug-in that crashes while playing | The app and the song survive, and the sound comes back without it | [Two processes](#surviving-a-crash) |
| Timeline or clip view first | Timeline | It is what exports a song. A track owns its clips and the timeline refers to them, so a grid can refer to the same ones |
| Project format | A folder: `project.json`, with a version, and beside it the plug-ins' settings and audio files | Readable, and it diffs |
| Formats | VST3 on both, Audio Units later | All of ours are VST3. Audio Units wait for [rules_juce#27](https://github.com/muchq/rules_juce/issues/27) |
| Name | MuchQ Studio | It goes in the bundle ID and the project's file type, which can't change later |

## Surviving a crash

The app is two processes. One has the window and the song. The other is the engine, with the sound
card, every plug-in and the plug-ins' own windows.

- **It costs no latency.** Sound never crosses between them, only edits, meters and saved settings.
- **When a plug-in crashes**, the app starts the engine again from the song and the last settings it
  was sent. The plug-in to blame stays off until the player turns it back on.
- **An effect that is off silences what it is on**, its track or the whole mix, until the player turns
  it on and it has loaded, or they bypass or remove it. It may be a limiter, and what it held back could
  hurt. The sound goes past one that was never there, as it isn't installed or can't be loaded, and the
  window says so.
- **Knowing which one:** before running a plug-in, the engine writes its number to memory both
  processes share, which outlives it. If it stays in one call for a second while playing, or 30
  while loading, that plug-in has hung.
- **A plug-in's window, timers and threads** run outside those calls. There the engine looks for whose
  code it was in. When two tracks have the same plug-in, it is the one with its window open.
- **When nobody is to blame**, as when something else ends the engine, they all load again.
  After the third time in a row, each within 10 seconds of playing, the engine stays off until the
  player starts it.

What it doesn't do:

- All sound stops until the plug-ins have loaded again. The song goes on from there.
- A plug-in can still damage another's memory, so the wrong one can get the blame.
- Knob turns made in a plug-in's window since its settings were last sent are lost.
- An Audio Unit doesn't say where its code is, so outside those calls nobody is to blame for it.

If that isn't enough, for jamming above all, a plug-in that has crashed can get an engine of its
own. That one does cost time in every block, to pass the sound over, so it is only for those.

## Exporting

A third process renders, with its own copies of the plug-ins and the settings they have at that
moment. A plug-in that crashes there ends the export and nothing else, and files that were there
stay as they were.

The files are 32-bit floating point, at the rate of the output that plays. So they have the samples
that the player hears, except that solo changes no export, as it is for listening. One that is too
loud can still be turned down.

**A track's file has what the track adds to the mix.** The whole song plays in one mix, whichever
files are asked for, and each file taps it. So a track sounds as it does in the song, even if another
one changes it, and the files add up to the mix. One whose instrument plays without notes gets a file.
One that adds nothing gets none. If an earlier export to the same folder is replaced, it loses the one
that it had there, and so does one that is muted, even if its instrument can't play now. One that isn't
muted keeps its old file if its instrument can't play, and the player is told that it is left out. The
same goes for one with an effect that is off. While one on the mix is, only the tracks' own files can be
exported.

They add up to the sample, but for the end. A song's file and its tracks' are separate exports, and
each ends once what it writes has fallen silent. So one can go on after the other, close to silence.
What still rings after 30 seconds is faded in each file by itself, so there they are a rounding apart.

A file is for each thing that goes straight into the mix, a track or a bus. Those files add up to the
mix as it is before its own effects and volume, which act on all of it at once.

- The tap is after the track's own effects, volume, pan and automation, and after delay
  compensation, so that the files line up.
- What a track sends is in the bus's file and not in its own, as an echo is of several at once.
- The tracks that go to a bus also get files, in a folder with its name. With what is sent there, they
  add up to what goes into the bus, before its effects and volume, so they are for mixing it again and
  don't replace its file. Only the files outside those folders add up to the mix. With both, the bus
  is there twice.
- A track that is muted gets no file. An export plays a muted one that a sidechain listens to, as when
  a kick that nobody hears ducks the bass.
- An export over an earlier one takes away the file that a track had outside the folders if it goes to
  a bus now. It leaves the other files that it doesn't write, as they may not be its own. So after a
  bus is deleted, or a track leaves one, only a new folder adds up.

## Bouncing

**A bounce is an export of one track before its volume, pan and sends**, which the audio then goes
through in its place. So the mix stays the same, and so does what a sidechain hears of the track. What
plays the same each time is the same to the sample, but for what rings on after the song's end at less
than -80 dB.

- **A track in place** becomes an audio track. **On a new track** is right below, and the old one is
  muted, with all it had.
- **A clip goes to a new track** with the same volume, pan and sends, and leaves its own. An effect
  there no longer hears it with the clips that stay, so a compressor can act otherwise. Nor does a
  sidechain or a modulator that is on its old track.
- **Undo brings back** the instrument, its effects and their settings. Once the song is closed only a
  muted track can, so that is the way to keep them.
- A track whose notes a modulator follows isn't bounced in place, as its notes would go.
- The file of a track is as long as the song, and goes on until the track has rung out. An echo, or an
  instrument that plays by itself, can be heard long after the last clip. It is at the rate that
  plays, in 32-bit floating point, so nothing clips.
- The clip ends with the song, or once the track has rung out if that is later. The quiet that the
  file ends with isn't in it, so the song gets no longer with each bounce.
- What would take more than a day isn't bounced, as no sound can be longer.

## Long sound files

**A sound file of more than 10 seconds is read from disk as it plays.** Shorter ones are in memory
whole.

- **What is in memory** is the next 4 seconds from where the song is, from the start of the loop, and
  from where the song was started. So going round and starting again miss nothing. What was just played
  stays for 3 seconds, as it can still sound until an edit or a jump takes hold.
- **Play, edits and a new tempo wait for the disk**, but for half a second at most. After that, edits
  don't wait again until it has caught up.
- **The sound never waits.** What wasn't read in time is silent, without a click, and the bar says so.
- **An export does wait**, so it is always the same. It stops if a file has gone meanwhile.
- No file is longer than a day, so that one that is broken can't ask for more memory than there is.

## Mixing

- **Pan is a balance.** To a side, the other side gets quieter. So a stereo synth stays stereo, a track
  in the middle has the samples that its plug-in made, and panning never makes anything louder.
- **Mute is part of the song, and solo is not.** Mute is saved, can be undone and is in an export. Solo
  is for listening, and goes when another song opens. While anything is soloed, only the sound that
  goes through it on its way to the mix is heard. So a soloed track is heard with its buses, a soloed
  group with all of its tracks, and a soloed return with only what is sent there. With two soloed, one
  before a bus and one after it, all that goes to that bus is heard, as each way has one level. The
  window says so when either silences the chosen track.
- **A track that is muted plays on unheard**, so it comes back in the middle of its notes. An export
  doesn't play it unless something listens to it, so a plug-in that crashes can be muted to get the
  rest.
- **Main, which is all of them together, has a volume and a pan too**, after the mix's effects, on a
  row under the tracks. The metronome goes past them, and the files of each track don't have them.
  It has no mute or solo. Its meter, as the one across the top, is of all that is heard, so it has the
  metronome too.
- **A drag is heard as it moves, and is one step to undo.** Any change takes up to 20 ms, rounded up
  to whole blocks, so that nothing clicks.

## Effects

- **A track's effects come before its volume, pan and mute**, and the mix's after all of the tracks. The
  metronome goes past them all, so a limiter doesn't duck for it.
- **What is late holds up the rest.** Wherever sound meets, in a bus, the mix or a sidechain, it waits
  for the latest, up to a second, so it stays lined up. One that is bypassed is as late as before, so
  bypassing it moves nothing. An export leaves out the silence that this puts at its start, by how
  late they are as it begins. A key played by hand waits as long, and is recorded where it was heard.
  The playhead doesn't wait, so it is ahead by as much.
- **What the player does in a plug-in's window is a step to undo.** That is a change while they hold a
  knob, or one that the plug-in says it had while its window is open. What a curve moves isn't, nor what
  a plug-in says in the half second after it is restored or its window opens. One that says nothing of a
  change has no step for it. Changes less than half a second apart are one step. A step keeps the
  settings of that plug-in alone, and the song's own steps keep none. They go back into the plug-in as it
  plays, so it isn't loaded again. The keys for Undo and Redo work there too. On a Mac the plug-in is
  asked first, and X11 has no way to ask.
- **Adding, removing, moving and bypassing one fades** and is a step to undo. One that comes back has the
  sound that it had.

## Buses

- **A group and a return are the same thing**, a bus. It is a track without an instrument, with the
  sound that others send it, and its own effects, volume, pan, mute and solo. All of a track goes to
  one bus or to the mix, and some of it can go to others besides. A bus can go to another.
- **A send comes after the volume, pan and mute**, so an echo fades with its track.
- **A sidechain hears a track or a bus after its effects and before its volume, pan and mute**, so
  muting a kick doesn't stop it from ducking the bass. Solo doesn't either. A plug-in with nothing
  chosen has no sidechain, and hears itself if it wants one. Turning it on or off means getting the
  plug-in ready again. What it is on is silent meanwhile, as what it holds down could be loud.
- **Nothing can hear itself.** The menus leave out what would, and a song that has it is refused.
- **Deleting a bus** sends its tracks to the mix.

## Automation

- **Volume, pan, the level of a send and any parameter that a plug-in offers** can follow a curve, on
  a track or a bus. So can all of these but sends on the mix. A curve is points on the timeline with
  straight lines between them. Two points in one place are a step. A volume is straight in decibels.
- **A curve wins** over the fader or the knob that it moves, but mute still silences. While the song
  stands still, volume and pan stay where they were, and a plug-in's knob can be turned by hand, unless
  another plug-in moves it.
- **It lands on its sample.** What moves is worked out at each point and every 64 samples between
  them, counted along the song and not by blocks, so an export has the samples that were heard. A step
  in volume or pan takes as long as any other change to the mix, so it doesn't click.
- **It is in time with the sound.** An effect behind a late one is turned as the sound of that place
  comes to it, and a volume the same.
- **Only a plug-in whose own parameters move** is asked for its sound in shorter parts.
- **Taking hold of a knob** in a plug-in's own window has the lane of its track show that one, if the
  lane is open and no point in it is held. That is no edit. Several at once are a preset's, and
  change no lane.
- **A send's curve takes the place of its level**, and follows the volume, as the level does. Nothing
  else can move it yet.
- **Drawn under its track**, one curve at a time, with points on the beat. Curves are part of the
  song, and which ones show is not. Another instrument starts without the curves of the last.
- **Playing a song is no edit.** What a curve did to a plug-in's settings is saved with the song, but
  doesn't make it ask to be. If the plug-in never says that its settings change, a knob that the player
  turned since a curve last moved it is taken for that too.

## Plug-ins that move others

- **One output of a plug-in can move** the volume or pan of any track, bus or the mix, and any parameter that
  a plug-in offers. One envelope can so shape several instruments. It goes nowhere itself, though a
  sidechain can listen to it.
- **It adds to the curve, or to the fader.** Several on one thing add up, and stop at the ends of its
  range. A full output times a depth of 1 is the whole range. A parameter has a curve for this, of one
  point if it is to stay in one place, since the knob itself moves.
- **It goes on while the song stands still**, by the keys that are played on its own track, or on one
  that it follows.
- **A parameter follows every 64 samples**, as a curve does, and an export has what was heard. Volume
  and pan follow on each sample. A change to or from silence takes about a millisecond, not a
  fader's ten, so a pluck keeps its attack.
- **It is in time with the sound**, as a sidechain is. Only an instrument can't wait for an envelope
  that is late.
- **If it crashes**, what it moved goes back to its curve or fader. Nothing is silent for it.
- **Nothing can move itself**, or anything that moves it.
- **A track moves others instead of being heard**, which is "Use as Modulator" in its menu. It then has no
  mute, solo, volume or pan. A lane's menu has what moves it, from which output and how far.
- **It has the notes of the tracks that it follows**, besides its own, and the keys that are played
  there. So an envelope starts with each note of the synth that it shapes. A key that several of them
  play is held until the last ends.
- **Any plug-in can be the one that moves them**, made for Studio or not. Few say that they are for
  it, so the track's menu has effects too. Outputs that it leaves off are turned on, until the track
  is heard again. It has notes and keys but no sound, so one that follows what it hears stays still.
- **Its effects are only for what a sidechain hears of it.** What it moves comes before them.
- **An export of each track** has no file for one that moves others, but the rest have what it did.

## The engine

[`libs/engine`](../libs/engine) is for any project that plays plug-ins. It depends on JUCE and on
nothing else in this repo, which `engine:independence_test` checks. It moves to a repo of its own
when a second project wants it.

## Phases

Each is useful alone. Phase 1 is several PRs, and the rest get an issue each when they are next.

**1. Play one plug-in**

- **1a. Find and load.** Scan in a separate process, load a VST3, play it, restore its sound.
  No window and no sound card, so CI covers it on Linux. In
  [`libs/engine`](../libs/engine).
- **1b. Project.** One track with an instrument, saved and reopened. A missing plug-in is named,
  and its settings survive another save. Work that isn't saved goes in a file beside the project. In
  [`libs/project`](../libs/project).
- **1c. Play it.** The engine in its own process, started again when it dies, in
  [`libs/engine`](../libs/engine). It has the sound card and every keyboard, plugged in at any time,
  so a key reaches its plug-in without going through the app. The synths' own apps use the same code.
- **1d. A window.** Pick a plug-in, open its editor, save and open. It keeps the song as it changes,
  one that was never saved too, and offers that back after a crash. One program is the app, the engine
  and the scanner. In [`apps/studio`](../apps/studio). CI opens it on a Mac.

- **1e. Settings and About.** Which folders to look for plug-ins in, what a scan skipped, what a new
  track has on it, and sound and keyboards in one place.
  ([#2154](https://github.com/muchq/MoonBase/issues/2154))
- **1f. Plug-ins from other makers**, tried and then kept working by CI, which plays two of them.
  ([#2155](https://github.com/muchq/MoonBase/issues/2155))

**2. Sequence.** MIDI tracks, recorded or drawn, on a timeline with a piano roll. Tempo, time
signature, loop, metronome, quantize and undo. Offline render of the song, its loop, a
selection or each track. The first version that can make a song.

- **2a. The engine keeps time.** Notes on any number of tracks, tempo changes, a loop, start and
  stop. No window, so CI covers it. In [`libs/engine`](../libs/engine).
- **2b. The song.** Clips, tempo and time signature in the project, tracks that keep their ID, and
  undo. Autosave writes only the settings that changed, and not on the message thread.
- **2c. A timeline.** Several tracks, recording from a keyboard, the loop and a metronome. Each note
  is in the song as soon as it ends, so a loop plays it the next time round and a plug-in's crash
  can't take it. In [`apps/studio`](../apps/studio).
- **2d. Export and a piano roll.** The song, its loop, a selection or each track to WAV files,
  and drawing and quantizing notes.
- **2e. A loop that can be moved**, by its middle or its ends, on the ruler. ([#2152](https://github.com/muchq/MoonBase/issues/2152))

**3. Mix.** Effects, sends, returns, groups, meters, automation and delay compensation. Audio Units on
macOS, if anyone needs one by then. JUCE's ID for one is weaker than for a VST3, so the project saves
its three codes as well.

- **3a. A mixer.** Volume, pan, mute, solo and a meter for each track, beside its clips.
- **3b. Effects.** A chain of them on each track and on the mix, with delay compensation.
- **3c. Sends, returns and groups.** With files of their own in an export. All of them are buses. And
  sidechains.
- **3d. Automation.** Of the mixer and of any parameter that a plug-in offers. First the engine plays
  curves, live and in an export. Then the song keeps them, and they are drawn under each track.
- **3e. Plug-ins that move others.** An LFO or an envelope of ours that moves parameters of other
  plug-ins, on any track. First the engine, then the song and the window, then the plug-in.
  ([#2158](https://github.com/muchq/MoonBase/issues/2158))
- **3f. The whole mix.** Its volume and pan, and lanes for those and its effects. And a curve for a send.

- **3g. A beta.** Studio comes from MuchQ Installer and the website, to testers first
  ([#2169](https://github.com/muchq/MoonBase/issues/2169)).
- **3h. What got in the way of making a song.** First menus on a right-click, names to type over, the
  last songs in the File menu, words on whatever has only a letter, and notes that are typed while a
  plug-in's window is in front. On Linux those stop once the player clicks in a plug-in, as it has the
  keys from then on. Then strips side by side to mix on, each with its sends as knobs and a meter. One
  bar at the top with what every editor has there
  ([#2171](https://github.com/muchq/MoonBase/issues/2171)). Notes picked, copied and doubled in the roll
  ([#2168](https://github.com/muchq/MoonBase/issues/2168)). Undo for what is done in a plug-in's window
  ([#2182](https://github.com/muchq/MoonBase/issues/2182)). Instruments and effects on the tracks and the
  strips, and no panel for those of the chosen one. Then a first look for plug-ins that is quicker and
  says how far it is, and the mixer under the tracks or in their place.

**4. Audio.** This one, as songs need samples.

- **4a. Audio clips.** In: tracks that play WAV and AIFF files, dragged in, moved, cut, split and looped.
  The song keeps copies of its files beside it. FLAC comes once rules_juce builds it.
- **4b. Bounce.** In: a clip or a track as audio, in place or on a new track, and back again.
- **4c. Recording** from an input or another track. In: long files are read from disk as they play, as
  memory is soon full otherwise.

**5. Clip view.**

**6. A score view**, for those who write for an orchestra. The notes of the roll on staves, to read
first and then to edit. ([#2153](https://github.com/muchq/MoonBase/issues/2153))

## Performance

Budgets are for one core at 48 kHz and 64 samples, where a block is 1,333 µs. Each PR that makes one
possible measures it.

| What | Budget | Measured | From |
|---|---|---|---|
| What hosting adds to a plug-in's own time | 1% of a block | 1.6 µs, 0.1% | 1a |
| Moving every control of Moono each block, before a note | 3% of a block | 24 µs, 1.8% | 1a |
| Scanning a plug-in, in its own process | 100 ms | 16 ms | 1a |
| Allocations while playing, from the first note | None | None, in a test | 1a |
| The first scan, of 25 plug-ins that take a second each | Several at once | 9 s on 4 processors, from 25 s | 3h |
| Opening the app with nothing new to scan | No plug-in opened | None, in a test | 1b |
| From a crash to sound again, with 8 of our synths | 1 s | 0.2 s, without a sound card to open | 1c |
| 32 empty tracks, each with its gain and meter | 5% of a block | 2.5 µs, 0.2%. With 10,000 notes on each, 3.7 µs, 0.3% | 2a, then 3a, 3b and 3c |
| The same with an effect on each, apart from its own time | 5% of a block | 6 µs, 0.4%. If one is late and the rest wait for it, 18 µs, 1.3% | 3b, then 3c |
| And with each in one of 4 groups, and sending to 2 returns | 5% of a block | 8 µs, 0.6%. If one is late, 30 µs, 2.3% | 3c |
| 32 tracks that each play one of 1,000 pieces of a sound file | 5% of a block | 13 µs, 1.0% | 4a |
| Memory for a sound file of any length | 10 MB | 6 MB in stereo at 48 kHz, for 16 s of it. More for 3 s after a jump or an edit | 4c |
| 32 tracks with an effect each, and all of their volumes and pans moving | 5% of a block | 13 µs, 1.0%. If one is late, 16 µs, 1.2% | 3d |
| The same with a parameter of each effect moving instead, apart from its own time | 5% of a block | 7 µs, 0.5% | 3d |
| One envelope moving the volumes of all 32 | 5% of a block | 21 µs, 1.6% | 3e |
| The same, each going to a bus and two sends | 5% of a block | 58 µs, 4.3% | 3e |
| The same with a parameter of each effect, apart from its own time | 5% of a block | 7 µs, 0.5% | 3e |
| 32 tracks, each to a bus and two sends, whose levels all move | 5% of a block | 26 µs, 2.0% | 3f |
| Autosave after an edit | Off the message thread. All of the notes, but only the settings that changed | 9 ms for 10,000 notes beside 80 MB of settings, 0.3 s for 320,000 | 2b |
| Writing a recorded note into the song | 10 ms of the message thread | 0.4 ms on a track of 10,000 notes, 5 ms on one of 100,000 | 2c |
| Offline render | No sleeping and no real-time clock | 8 times as fast as it plays, for 8 of our synths with 8 notes a second each | 2d |

Times were taken by hand on a 4-core Linux cloud VM. The allocation test counts the host and the
plug-in together.

- **The audio thread's code is marked, and CI fails a test in which it allocates, locks or makes a
  system call.** What is let through says why beside it. Two locks of JUCE's are out of its sight. One
  is around each block of the output, outside our code, and others hold it as an output is opened or
  closed. The other is around each block of a VST3, and they hold it as the plug-in is reset or set up
  again. It spins, which the check can't see, and no test with a real VST3 runs under a sanitizer.
  Tests of their own say that the audio thread waits for no thread that is stopped anywhere in a
  change, and that the engine has touched all of its memory before it plays.
- **One audio thread until a real song needs more.** The engine works from a list of what to run
  in order, rebuilt off the audio thread and swapped in whole. That is also what running tracks in
  parallel would need.
- **A note is one block late, always.** It lands as far into a block as it came into the last one.
  Playing it at the start of the next would be sooner on average and uneven, which is worse to play.
- **Warm a plug-in up before it plays.** JUCE's lists of notes grow as they fill, on the audio
  thread. `Load` fills them first.
- **Only automate what a plug-in offers.** JUCE gives every synth 2,080 hidden parameters for MIDI
  controllers, and moving them all takes longer than three blocks last. `isAutomatable` leaves them out.
- **Live and offline share one render function**, so they can't differ and one benchmark covers both.
- **It takes a block of any length.** One is split where a loop goes round or the tempo changes.
  JUCE applies every parameter change at the start of a block, so automation lands on its sample
  only if the engine splits the block there. Each split costs the hosting time again.

## How each promise is tested

| Promise in #2020 | Test | Phase |
|---|---|---|
| A plug-in that hangs or crashes in a scan is skipped | Two plug-ins built to do that | 1a |
| After a crash of the app itself, the work of all but the last two seconds is offered back | The app is killed on a virtual screen | 1d |
| A plug-in that crashes or hangs while playing loses nothing in the song, and the rest play on | Two plug-ins built to do that on a note | 1c |
| A key plays on time | Notes sent at known times, and the samples they land on | 1c |
| Nothing allocates while playing | Count every call to `malloc`, the plug-in's too | 1a, then each phase |
| The sound waits for nothing | The engine's tests under Clang's real-time sanitizer, and a thread that is stopped in the middle of a change | 4c |
| A missing plug-in keeps its settings | Open and save without it, then open with it | 1b |
| Linux projects open on macOS | A saved project in the repo, opened on Linux from 1b. On macOS by hand, until CI runs tests there | 1b |
| Saving never loses work | A disk that fills up partway | 1b |
| Undo never loses a sound | A deleted track brought back, and an edit taken back after its plug-in changed by itself | 2b |
| A knob or a preset is one step to undo, and keeps the notes that are held | A plug-in that is dragged, restored while it plays and heard, and one clicked in its window | 3h |
| Notes land on their sample across tempo changes and loops | A plug-in that writes a click for each note | 2a |
| An offline render matches live | A file of a song, compared sample by sample with the engine playing it in blocks of several sizes | 2d |
| The files of the tracks add up to the mix | Each sample of their sum, compared with the song's file, with nothing on the mix itself. The same of what goes into a bus | 2d, then 3c |
| Sounds land on their sample across tempo changes and loops, and nothing clicks where they are cut | Files whose samples say which they are, and the greatest step between two samples | 4a |
| Automation lands on its sample across tempo changes and loops | A plug-in that writes its parameter's value to every sample | 3d |
| An envelope on one track moves what is on others, in time | One whose output is known, across tracks, behind late plug-ins, in blocks of several sizes and in an export | 3e |
| Starting, stopping, adding a track, loading a plug-in, mixing, changing its effects or where it goes never clicks | Do each while a held tone plays, and look for a jump | 2c, then 3a to 3c |
| Tracks stay lined up | A plug-in that is late by a known amount, on a track, a bus or the mix, live and in an export. For a sidechain, that what it hears cancels the same sound | 3b, then 3c |
| A bounced track leaves the mix the same | Render before and after | 4 |
