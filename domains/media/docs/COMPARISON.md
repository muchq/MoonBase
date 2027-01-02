# Studio beside other workstations

For [#2198](https://github.com/muchq/MoonBase/issues/2198): what Studio does, what others do, why
they differ, and whether to keep, change or measure ours. The engine, the disk and recording come
first, as [#2190](https://github.com/muchq/MoonBase/issues/2190) builds on them.

**How to read it**

- Each claim about another program has its source beside it. **Guess** marks what no source says.
- Numbers are the named party's own, on their machine. Nothing here was measured on ours, but the
  table in [`WORKSTATION.md`](WORKSTATION.md#performance).
- Ardour, Audacity, Qtractor, Zrythm, LMMS and Carla are under the GPL, and Tracktion Engine is
  under the GPL or paid for. They were read for the approach. No code is copied.
- What could not be opened is under [Not found](#not-found). Ableton's and Steinberg's help sites
  refused most requests, so less is known of Live and Cubase than of the rest.

## What to change

Most useful to players first, in each part.

### Before or in phase 4c

| | Change | What the player gets | Where |
|---|---|---|---|
| 1 | A take can be read before it is finished, is in the song from its first second, and stops before the disk is full | A crash costs a second of a take, and not the take | [Recording](#recording), amend #2190 |
| 2 | A track that is played or monitored live doesn't wait for the late plug-ins of others | Today a limiter on one track delays every key, and it would delay every monitored voice | [Delay compensation](#delay-compensation), new issue |
| 3 | What is read ahead belongs to what plays now and next, and follows the playhead. No start is kept for each clip | Play, a jump and a loop mostly land inside a clip, where a kept start is no help | [Disk](#disk), amend #2190 |
| 4 | #2190 says where a take lands in each of three cases, by the rule that keys already have | Takes that line up with the notes played beside them | [Recording](#recording), amend #2190 |
| 5 | Peaks are kept in a file beside the song, and written as a take is | A long take is drawn as it is recorded, and isn't read whole each time the song opens | [Waveforms](#waveforms), new issue |
| 6 | Two clocks are left to the system: the Mac's joined device, and on Linux the system's device. **Guess** for Linux | A long take that doesn't drift, without a resampler of ours, which none that was found has | [Recording](#recording), amend #2190 |
| 7 | CI looks for locks and system calls on the audio thread | Fewer dropouts, as 4c adds the threads that read and write beside it | [Testing](#testing), new issue |

### After

| | Change | What the player gets | Where |
|---|---|---|---|
| 8 | An export says how loud it is, and its true peak | It is what a finished track is judged by, and Studio has no meter for it | [Mastering](#mastering), new issue, with #2196 |
| 9 | Earlier saves are kept | Something behind a save that went wrong, or is regretted | [The song](#the-song), new issue |
| 10 | A clip has fades and a gain, and two that meet cross-fade | Recorded sound can be cut and joined without a click | [Editing](#editing-and-mixing), new issue |
| 11 | A send can come before the fader | A headphone mix for whoever is recorded | [Editing](#editing-and-mixing), new issue |
| 12 | An export can have another rate than the sound card | A song made at 48 kHz as a file at 44.1 | [Mastering](#mastering), in #2196 |
| 13 | The times in `WORKSTATION.md` come from benchmarks that CI runs | An engine that got slower is seen before it is released | [Testing](#testing), new issue |

### What #2190 should also say

Each is under [Disk](#disk) or [Recording](#recording).

- Play waits until what it needs is filled, and so does a jump, while the old place plays on. Then
  nothing is missing, as it asks, without kept starts.
- A take begins on a tick, the next after its first sound.
- A number that the player can add to the latency of each device.
- 32-bit floating point, and RF64 once a take passes 4 GB.
- A gap in a take is silence, and is told.
- A crash of any plug-in ends every take, and each is kept.
- A loop records one file through all its rounds.
- What is monitored is heard after the track's effects, and recorded before them.

## What to measure

- How many of our synths one core plays at 64 samples. It says when tracks need more threads.
- Whether a plug-in that waits for the player in a dialog for 30 seconds is taken for one that
  hangs. ([Plug-in safety](#plug-in-safety))
- How long a track takes to fill after a jump, on a slow disk. It sets how far to read ahead.
- Whether the system's device on Linux keeps two sound cards in time for an hour.
  ([Recording](#recording))
- Other makers' plug-ins with a parameter that moves, as that splits their blocks.
  ([Time](#time))
- Whether the audio thread is the first to touch any memory. ([Testing](#testing))

## What to keep

Each has its reason in its section, to go into `WORKSTATION.md` once agreed.

- **Engine:** one audio thread. The plan that is swapped whole. Waiting for what is late, up to a
  second. Automation in time with the sound. No rendering ahead.
- **Plug-ins:** one engine process for all of them.
- **Time:** ticks of 960 to a quarter note. Tempo in steps. Automation every 64 samples.
- **Disk:** a late disk is silence. An export waits for the disk.
- **The song:** a folder with `project.json`. A newer file is refused. A missing plug-in keeps its
  settings. Undo by whole songs.
- **Mixing:** one kind of bus. Pan as a balance. Where a sidechain hears. Solo that isn't saved. A
  bounce before the fader.
- **Mastering:** floating point without dither.

## Engine

### Threads

**Ours.** One audio thread runs the plan in order. There are no workers.

**Others.** All that say so spread tracks over about one thread fewer than there are cores, and
none splits one track's chain.

- Ardour: a thread and helpers, `max(cores − 1, 2)` by default. A route runs once all that feed it
  are done. "The DSP is parallelized at the track level" [[1]][ardour-threads] [[2]][ardour-graph].
- Tracktion Engine: finer, by node. Nodes that are ready go into a queue without locks, which the
  audio thread and a pool empty. Its author gives "20% faster" than the engine before it, and
  "~25% is typical", on no named machine [[3]][tracktion-talk] [[4]][tracktion-news]
  [[5]][tracktion-player].
- Logic: "A track and all its plug-ins are processed by a single thread", and so is a live track
  with all that its sound goes through [[6]][logic-devices].
- Pro Tools: as many real-time threads as logical cores less one, or less two from 12 cores, and
  as physical cores less one if told to limit them. Its guide says so for Intel Macs only
  [[7]][pt-guide].
- Reaper: the device's thread and workers [[8]][reaper-guide].
- On a Mac, the workers of Reaper, Ardour and Tracktion join the device's audio workgroup
  [[9]][reaper-log] [[10]][ardour-coreaudio] [[11]][tracktion-pools]. Bitwig's notes for 4.3 name
  workgroups too [[12]][bitwig-43].
- Live, by slides of Ableton's from 2025: a queue of work for each thread, which idle threads
  take from, "can scale better" than one queue for all. That was tried at blocks of 32 at 96 kHz on
  two M1 Macs [[13]][ableton-adc25].

**Why they differ.** They are built for a hundred tracks. Ours has cost 4.3% of a block at most for
32, apart from the plug-ins' own time, by [our table](WORKSTATION.md#performance). So the plug-ins
are what would fill a core.

**Keep, and measure.** When a real song takes half a block, run tracks side by side as Ardour does:
a track when all that feed it are done, a chain on one thread, and the workers in the workgroup on a
Mac. The sorted plan is the start of that. Tracks also share the buffers that they work in, and a
hang is blamed by one place in memory for the audio thread, where each worker would need its own.

### Changing while it plays

**Ours.** The whole plan is copied, changed and sorted off the audio thread, then swapped by one
pointer. The audio thread marks the one that it uses, and the thread that edits frees the old ones.
Our own code on the audio thread takes no lock and tries none. JUCE takes one round each block of
the device, and one round each VST3.

**Others.**

- Tracktion: the same. The graph is rebuilt off the audio thread and handed over without a lock. A
  new node takes over what the old one held, by an ID that stays, as otherwise there is "a
  gap/inconsistency in playback and hence a glitch" [[3]][tracktion-talk] [[5]][tracktion-player].
- Ardour: three ways. The list of routes is copied to be changed, and readers keep the old one
  until they are done. The order to run them in is built
  elsewhere and stored atomically. But a change to one route's processors takes a lock that the
  audio thread tries, and if that fails it does nothing in that block and counts a dropout
  [[14]][ardour-rcu] [[15]][ardour-session] [[16]][ardour-route] [[17]][ardour-engine].
- Cubase fades a channel that moves between its two paths [[18]][cubase-guard-manual].
  Nothing was found for the rest.
- Timur Doumler warns against trying a `std::mutex` on the audio thread at all, as the unlock on
  the other side can be a system call [[19]][doumler-locks].

**Keep.** It is Tracktion's way, it has no block to lose as Ardour's has, and our own code tries no
lock.

### Delay compensation

**Ours.** Wherever sound meets, it waits for the latest, up to a second. A key played by hand waits
as long.

**Others.** There are two ways to line tracks up.

- **Play what is late early.** Reaper reads a track's media "in advance" [[8]][reaper-guide].
  Ardour starts each route at a place moved by its own latency, and keeps delays for sends and
  buses [[20]][ardour-latency-code] [[21]][ardour-sends]. Logic moves the regions, and in its "All"
  mode also delays strips for what is late on a bus or an output [[22]][logic-latency]. Qtractor
  plays a track "ahead" by its own chain [[23]][qtractor-latency].
- **Hold the rest back.** Tracktion wraps the shorter inputs of each sum in a delay, as we do
  [[24]][tracktion-sum]. Pro Tools delays each channel, by 16,383 samples at most at 48 kHz, which
  is a third of a second. A track over that gets none [[7]][pt-guide].

And for a track that is played live, most of these have a way out:

- Pro Tools suspends compensation on tracks that are armed or monitored [[7]][pt-guide].
- Live's "Reduced Latency When Monitoring" drops it for monitored tracks, which "may be out of sync"
  with returns [[25]][live-devices].
- Logic's Low Latency Mode bypasses plug-ins on the live track's way that are over a limit, and
  turns its sends off [[22]][logic-latency]. Cubase's Constrain Delay Compensation does much the
  same by hand [[26]][cubase-constrain]. Studio One lets only effects of 3 ms or less be heard on a
  monitored track [[27]][s1-setup].
- Reaper delays what is monitored, and since 7.34 can bypass plug-ins that are later than a
  limit while a track is armed [[8]][reaper-guide] [[9]][reaper-log].

**Why they differ.** Played early, what is late on another track's own chain costs a live player
nothing (**guess**: it follows from the way it works, and no manual says it in those words). What
is late on Main, or on a bus that the live sound goes through, is still waited for in either way.
Pro Tools and Live, which hold back, let the live track out, and Logic, Cubase, Studio One and
Reaper bypass what is late on its way. Ours holds back and lets nothing out. A look-ahead limiter on
any track delays every key, and in 4c every monitored voice.

**Change.** A track that is played or monitored live doesn't wait for others, as in Pro Tools and
Live. The plan already has how long each track waits, and a delay already fades to a new length.
Where a key is recorded doesn't change: it is where the song was heard when it was pressed. It is
less simple than it looks, and its issue should say these:

- What the track already has on it must stay in time. Its own notes and sounds would be early by
  what it no longer waits, so they are played that much later, before the keys or the input join
  them.
- In a group, what is waited for after the group is for all of it. The track is only let out if
  its group is.
- While it is live, what it sends to a return is early against the rest, and so is what ducks it
  by a sidechain. Live says so of returns.
- What is late on the track's own way stays. Studio can say how much that is.

Playing early would be the better cure and is far more work, as each track would go round a loop
at a sample of its own.

**Keep** the cap, which is three times Pro Tools', and automation that is in time with the sound,
which Logic also has [[22]][logic-latency] and Reaper leaves off for other makers' plug-ins
[[9]][reaper-log].

### Rendering ahead

**Ours.** None. Every track is made in the device's block.

**Others.** Four do it for tracks that nobody plays: Reaper's anticipative FX
[[8]][reaper-guide], Cubase's ASIO-Guard [[28]][cubase-guard], Logic's process buffer
[[6]][logic-devices] and Studio One's dropout protection [[27]][s1-setup]. Ardour doesn't ("it's a
live mixer" [[20]][ardour-latency-code]), and Tracktion, Live and Bitwig say nothing of it
(**guess**: they don't).

What it costs those that do:

- A fader is heard late [[18]][cubase-guard-manual].
- A track that becomes live moves between the two paths, with a fade in Cubase
  [[18]][cubase-guard-manual], and a heavy one can overload Logic as it is chosen
  [[29]][logic-overload].
- Reaper leaves out armed tracks, tracks with an open MIDI editor and, if asked, tracks whose
  automation is being written. Some plug-ins break [[8]][reaper-guide] [[9]][reaper-log].
- None of the four gives numbers of its own for what it buys.

**Keep.** It is for large songs at small blocks, which is not what Studio is for. It would be a
second path that has to give the samples of the first, against the promise that an export has what
was heard.

## Plug-in safety

**Ours.** The window and the song are one process. The sound card and every plug-in are another,
which starts again after a crash or a hang, without the plug-in to blame. Sound never crosses
between them. Each plug-in is scanned in a process of its own.

**Others.**

| Program | Where plug-ins run | After a crash |
|---|---|---|
| Live | In the app [[30]][live-crash] | The app is gone |
| Ardour | In the app, by choice [[31]][ardour-inprocess] | The app is gone (**guess**) |
| Reaper | In the app. Any plug-in can be given a process shared with others, or one of its own [[32]][reaper-guide-681] | Those in that process |
| FL Studio | In the app. Any plug-in can be "bridged", which the manual advises against unless needed [[33]][fl-wrapper] | Not said |
| Bitwig | Five choices: in the engine, one process for all, one for each maker, for each plug-in, or for each instance. Its guide names no default [[34]][bitwig-plugins] | The device offers to load it again, and the sound often plays on |
| Logic | Audio Units can run in a helper of the system's [[35]][apple-au-silicon]. Logic's own rule is not written down | An alert with a button to recover [[36]][logic-recover] |
| Waveform | A process that can be started again, since version 11 [[37]][waveform-11] | The plug-in is turned off |
| Zrythm | Bridged by default [[38]][zrythm-bridge] | Not said |

What a process for each plug-in costs, as each call to it wakes another process. No numbers
were found for one for each maker or each track.

- Apple: "IPC overhead ~40 µs per render cycle", 5.5% of a block of 32 at 44.1 kHz, on no named
  machine [[39]][apple-auv3].
- Ardour's author, as a model and not a measurement: 30 µs a switch, so 128 tracks of 3 plug-ins
  would take 7.7 to 23 ms of a block that has 1.3 [[31]][ardour-inprocess].
- FL Studio: "a small CPU overhead (approx 1-2% per plugin)" [[33]][fl-wrapper].
- MeldaProduction, of Bitwig in 2015 with 224 plug-ins: as long spent on managing them as on their
  sound, which others there dispute [[40]][melda-bitwig].
- No source says that a bridge adds a block of latency. The host waits for the answer within the
  block [[41]][carla-bridge].

A hang is mostly not looked for. Bitwig says that a host "is not responding" and offers to end it
[[42]][bitwig-hang]. Carla waits a second for each block and then turns the plug-in off
[[41]][carla-bridge]. Renoise took its check out again but for scans, as a plug-in that waits for
the player in a dialog looks the same as one that is stuck [[43]][renoise-hang].

Scanning apart from the app, with a list of what failed, is common. Reaper, Studio One and Ardour
scan in another process [[9]][reaper-log] [[44]][s1-scan] [[45]][ardour-scan]. Cubase says only
that a crash in a scan doesn't take it down [[46]][cubase-sentinel].

**Why they differ.** Bitwig keeps its engine apart from the plug-ins, in all of its choices but
the first, and pays for each call. Ours puts the engine in with them and pays nothing in a block, but all sound stops while it
starts again. By Apple's number and our sum, 64 plug-ins in processes of
their own would take 2.6 ms of our 1.3 ms block on one thread.

**Keep.** Nothing in a block is spent on it, a hang is found and blamed, which few others do, and the
song outlives any plug-in. `WORKSTATION.md` already has the way out for a plug-in that keeps
crashing, an engine of its own, which is Reaper's and Bitwig's choice for one plug-in. The price
shows in 4c: a crash of any plug-in ends every take, as under [Recording](#recording).

**Measure.** Renoise's lesson may be ours: whether a plug-in that waits for the player in a dialog
of its own for 30 seconds is taken for one that hangs. Magpie's doesn't block, and other makers'
may.

## Time

**Ours.** Notes, curves and clips are in ticks, 960 to a quarter note, as whole numbers. Tempo
changes are steps. A tick becomes a sample once, by way of seconds. A block is split where a loop
goes round, where the tempo changes, and where a parameter of a plug-in moves, which is worked out
every 64 samples along the song.

**Others.**

- **The unit.** 960 in Reaper's MIDI items and in Logic [[8]][reaper-guide] [[47]][logic-ticks].
  1,920 in Ardour, "to have as many integer factors as possible" [[48]][ardour-types]. Tracktion
  has seconds and beats as doubles and no ticks [[49]][tracktion-time]. VST3 gives the place in
  quarter notes as a double [[50]][vst3-context], and CLAP as a whole number of 2^31 to a beat
  [[51]][clap-fixed].
- **Ardour left samples and doubles** in version 7, as turning one into the other and back didn't
  give the same place, an event near the edge of a block could land in the wrong one, and a place
  in the music couldn't be found again after the tempo changed [[52]][ardour-timing]
  [[53]][ardour-time].
- **Tempo.** Ardour has ramps with an exact formula [[54]][ardour-tempo]. Tracktion has curves that
  it turns into steps, four to a beat, and splits the block at each [[55]][tracktion-tempo]
  [[56]][tracktion-nodeplayer]. Logic writes a curve as many tempo events [[57]][logic-tempo]. VST3
  has one tempo for a block and no ramp [[50]][vst3-context].
- **Automation.** VST3 takes points with a sample each, and says that a host sends them so that the
  plug-in can follow to the sample [[58]][vst3-params]. JUCE sends one point at the start of the
  block [[59]][juce-vst3-host]. Tracktion splits a block into parts of 128 samples for a plug-in
  with automation [[60]][tracktion-pluginnode]. Ardour split blocks for VST3 too until 6.9, which
  its developer calls "not necessary", and which "can lead to issues" [[61]][ardour-pigments].
  Logic's is "sample-accurate" and "very processor-intensive" [[62]][logic-automation].
- **A loop.** Ardour and Tracktion split the block where it goes round
  [[63]][ardour-loop] [[56]][tracktion-nodeplayer]. VST3 lets a host do so and doesn't ask for
  it [[50]][vst3-context].
- **Sound that follows the tempo.** In Pro Tools a track is counted in ticks or in samples, and
  sound on one in ticks moves with the tempo and isn't stretched [[64]][pt-ticks]. Reaper has the
  same choice for each item [[8]][reaper-guide].

**Why they differ.** Ardour's trouble came from places kept in samples and worked back into beats.
Ours are kept in ticks and become samples late, and tests have each on its sample in blocks of
several sizes. Only a key that is played goes the other way, once. Ours splits for VST3 because JUCE can't send a point inside a block.

**Keep** all of it. A ramp can be drawn as steps, as Logic and Tracktion do, and VST3 couldn't say
more. 64 samples is half of Tracktion's step.

**Note for 4c.** A clip begins on a tick, and a tick is 25 samples at 120 beats a minute and
48 kHz. So a take begins on the next tick after its first sound, with the rest of where it was
heard in the place that its file is read from, which is in seconds. Rounded to the nearest tick
instead, two takes of one sound are up to a tick apart.

**Measure.** Other makers' plug-ins with a parameter that moves. Ardour's report was of a synth
that changed pitch when its blocks were split. pluginval's author counts blocks shorter than the
one prepared as what a host may rightly ask for [[65]][pluginval-adc18], so such a plug-in is wrong,
and players will have it all the same.

## Disk

**Ours.** A file is read into memory whole, an hour at most, by a thread of its own, and changed to
the card's rate as it is read. #2190 plans to keep the start of each clip in memory and read the
rest ahead.

**Others.** The audio thread never reads. What stands between it and the disk is one of three
things.

- **A buffer that follows the playhead.** Ardour has one thread, the butler, for every read and
  write [[66]][ardour-butler]. A track has 5, 10 or 20 seconds, 10 by default, filled in pieces of
  65,536 to 524,288 samples [[67]][ardour-diskio] [[68]][ardour-config]. Reaper's default has been
  1.2 seconds since 2007, filled before it starts, with "Buffering" in the transport meanwhile
  [[9]][reaper-log]. Qtractor has 4 seconds for each clip, and holds a shorter one whole
  [[69]][qtractor-buffer]. Cubase loads 2, 4 or 6 seconds "prior to starting playback", by its help
  as a user quotes it [[70]][cubase-preload].
- **The file mapped into memory.** Tracktion maps it, and a thread touches the pages ahead of each
  reader, and the start of the loop as its end comes near [[71]][tracktion-cache].
- **All of it in memory.** Pro Tools can load a session's sound into RAM, nearest the playhead
  first [[72]][pt-guide-24]. Live has a RAM mode for a clip [[73]][live-clip]. LMMS reads files
  whole, up to 300 MB [[74]][lmms-sample].

None whose way of reading was found keeps only the starts of clips. Ardour's buffers belong to the
track, and Qtractor's to the clip, and both follow the playhead. Tracktion's author puts it the
same way in his ADC23 slides: a thread loads parts of a file ahead of where each reader will be,
the audio thread reads that memory without waiting, a jump needs a cache that is quick and a
cross-fade, and mapping doesn't help with compressed files [[75]][rowland-adc23].

**A jump and a loop.** Ardour's butler reads round the loop, so the buffer already has the next
round, with a cross-fade by default. After a jump to what isn't in the buffer, the track is silent
until it is filled again [[76]][ardour-reader]. Reaper and Cubase fill before they start.

**When the disk is late.**

- Silence, and the song goes on: Ardour, which says that the disk "was not able to keep up"
  [[76]][ardour-reader] [[77]][ardour-ui]. Live, where "disk overloads result in unwanted mutes"
  [[73]][live-clip]. Tracktion, which waits 3 ms and then clears the block with a fade of 40
  samples [[78]][tracktion-wave].
- The song stops with an error: Pro Tools, unless told to ignore it [[72]][pt-guide-24], and Logic
  [[29]][logic-overload].
- An export waits: Ardour "make[s] sure we've caught up with disk i/o" in every block
  [[79]][ardour-export]. Tracktion waits up to five seconds [[78]][tracktion-wave].

**Why they differ.** Kept starts let a sampler play any key at once. On a timeline, play, a jump
and a loop mostly land inside a clip, where a start is no help, and a song has as many starts as
clips. Mapped files are the least code, but a page that isn't there stops the audio thread, which
#2190 rules out, and our files are changed to another rate as they are read.

**Change the plan in #2190.**

- What is read ahead belongs to what plays now and what comes next on each track, some seconds of
  each, and follows the playhead. One thread fills it, and changes the rate. At 5 seconds, 32
  stereo tracks at 48 kHz take 61 MB.
- It is kept by its place in the file and not in the song. Then an edit, an undo or a new tempo
  while it plays leaves it good.
- Two clips that overlap are two readers at once, as two that cross-fade will be.
- Changing the rate has to give the same samples wherever it begins, or an export no longer has
  what was heard. Ours looks only at the samples around a place, so it needs some from before. A
  loop of a file at another rate has a seam worked out across its end and its start, which the
  thread has to keep.
- One open file for each file, however many clips play it, as Reaper pools its readers
  [[9]][reaper-log].
- While a loop is on, its start stays ready, as in Ardour and Tracktion.
- Play waits until that is filled, as Reaper and Cubase do, and a jump waits the same way while
  the old place plays on. That is some milliseconds on an SSD (**guess**, to be measured). Then
  nothing is missing after a jump, which #2190 asks for and Ardour doesn't give.

**Keep** silence for a late disk, as a song that stops loses more than one track for a moment. And
an export that waits, so that its samples are the same each time.

### Waveforms

**Ours.** The least and the greatest of every 256 samples, then levels 16 times as coarse, kept in
memory. The app reads each file whole to work them out, apart from the engine.

**Others.** Each of these four keeps them in files, written as the sound is.

- Ardour: a file for each source, one pair for every 256 samples, written as a take is. It is stale
  if the sound is more than six seconds newer [[80]][ardour-audiosource].
- Reaper: `.reapeaks`, up to 16 levels, with the source's size and date in its header to tell when
  it is stale [[81]][reapeaks].
- Audacity: every block holds its summaries, of 256 and of 65,536 samples
  [[82]][audacity-blocks].
- Pro Tools: one `WaveCache.wfm` for a session. Without it, opening is only slower
  [[72]][pt-guide-24].

**Why they differ.** Ours have been short samples until now, which are read in no time. Takes and
bounces are as long as the song.

**Change.** Keep them in a folder beside the song, under the name that the sound has there. The
song's files are copies with names of their own that are never written again, so ours can't go
stale, which is what the others' dates and sizes are for. The thread that writes a take works them
out as it goes.

## Recording

**Ours.** None yet. #2190 plans it.

**Others**, against each thing that #2190 asks for.

**Written as it goes.** Ardour and Tracktion hand the sound from the audio thread to a thread that
writes [[83]][ardour-writer] [[84]][tracktion-input]. Ardour's buffer is 5 to 20 seconds. When that thread falls behind:

- Ardour keeps the place and tells the player [[83]][ardour-writer], and has a setting to stop
  recording at a dropout [[68]][ardour-config].
- Audacity fills the gap with silence to keep the take in time, and marks it
  [[85]][audacity-rec].
- Tracktion's author: "Missed blocks… are impossible to recover" [[75]][rowland-adc23].

**After a crash.**

- Reaper "writes meaningful header so a power outage during recording will usually produce a
  readable file", and reads a WAV whose length was never filled in [[9]][reaper-log].
- Ardour writes a state of what is being recorded, and on the next open takes one that was left
  behind for a crash and brings the takes back [[86]][ardour-state].
- Audacity's project is a database with a journal. After a crash "you may lose the very last
  thing" [[87]][audacity-recovery].
- A CAF file can say that its length is unknown, and is then readable as far as it goes
  [[88]][caf-spec].

**Long takes.** A WAV ends at 4 GB, which is 3 hours of stereo in 32-bit floating point. Ardour
writes RF64, which is a WAV until it is too long, as 32-bit floating point [[89]][ardour-sndfile]
[[90]][ardour-session-config]. Reaper does the same for new users since 6.72 [[9]][reaper-log].
Logic offers CAF for takes that are too long for the others [[91]][logic-caf]. RF64 changes to its long form as a take passes 4 GB
[[92]][ebu-3306].

**A full disk.** Tracktion looks every half minute, and stops every transport when less than 50 MB
is left [[84]][tracktion-input]. Reaper can check the space too [[8]][reaper-guide].

**Where a take lands.**

- By what the driver says of its input and output, and a number that the player can add: Reaper
  [[8]][reaper-guide] and Tracktion [[84]][tracktion-input].
- Ardour says that measuring, with a cable from the output to the input, is "the only way to
  accurately learn" it, and has that built in [[93]][ardour-latency-manual].
- Live: while the track is monitored, "Keep Monitoring Latency in Recorded Audio" is on, so the
  take is where it was heard through Live. With monitoring off, it is moved by the whole latency
  [[94]][live-routing]. Reaper has an option for the same [[8]][reaper-guide].

**Two clocks.**

- A Mac joins devices into one, and corrects the drift of all but the one that keeps time
  [[95]][apple-aggregate]. JUCE asks for that when the input and the output differ
  [[96]][juce-coreaudio].
- On ALSA, JUCE opens both and corrects nothing [[97]][juce-alsa]. Ardour "won't resample to allow
  sync'ing different devices with different clocks", and sends people to JACK
  [[98]][ardour-two-devices], whose bridges resample, zita-ajbridge to one part in a million
  [[99]][alsa-in] [[100]][zita-ajbridge]. Bitwig joins devices with a clock that the player picks
  [[101]][bitwig-dashboard].

**A loop.** One lane of takes for each round is what Logic, Live, Cubase and Bitwig do
[[102]][logic-guide] [[103]][live-comping] [[104]][cubase-record-modes] [[105]][bitwig-guide]. Pro
Tools writes one file with all the rounds in it [[72]][pt-guide-24], and Ardour also records on
through them [[83]][ardour-writer].

**Monitoring.** Off, on, or by itself in Live and Ardour [[94]][live-routing]
[[106]][ardour-monitoring]. Reaper records the input by default and can record a track's output, with
its effects [[8]][reaper-guide].

**Why they differ.** They don't yet, as ours isn't built. #2190's plan is close to what the others
do. What follows is where it says less than they do, or something else.

**What that means for #2190.**

- **Where a take lands: one rule, said for three cases.** Ours puts a key where the song was heard
  when it was pressed, not where the key's own sound was heard
  (`AKeyIsWhereTheSongWasHeardWhenItWasPressed`). #2190 has the same rule for sound, and should say
  so, as a take and the notes played beside it then agree.
  - *From an input:* back by the input, the output, and all that the song waits for on its way
    out, Main's plug-ins too. With 5 ms in, 5 ms out and a limiter of 20 ms on Main, that is 30 ms.
    It is the same whether the player hears the take through Studio, through the sound card or in
    the room.
  - *From another track, a bus or Main:* back only by how late the sound is where it is taken
    from. It crosses no input and no output.
  - *Live's default is the other rule* for a take that is monitored: it stays where it was heard
    through Live, as if the player had played early for it. Reaper has that as an option. Ours
    could, if players ask. Which is right depends on the player: a singer also hears the room.
- **A number to add, for each device.** Drivers are often wrong by some samples. Measuring with a
  cable can come later. The engine's test device can be the cable now.
- **A take that can be read unfinished.** The header is written with a length from the start and
  again each second, or the reader takes the length from the file's size. Today ours refuses a file
  that is shorter than its header says (`SaysThatOneWithoutItsEndCannotBeRead`).
- **The take is in the song from its first second**, as a note is as soon as it ends, with its
  length taken from its file when the song is recovered. Otherwise the file survives and nothing
  knows of it. That is Ardour's state of what is being recorded.
- **One second is the promise for a crash, not for a power cut.** What has been given to the system
  outlives our processes, so nothing has to be forced to the disk. Each second does have to be
  given to it, and not wait in a buffer of ours.
- **A gap is silence, and is told.** When the writing thread is late, the take keeps its length, as
  in Audacity.
- **Stop before the disk is full**, so that the song can still be saved. Tracktion's look every half
  minute is too seldom for us: 16 inputs write 92 MB in that time, by our sum. Look with each
  second that is written, and end the take as well when a write fails.
- **32-bit floating point**, as the sound of another channel can be over full scale, and RF64 once
  a take passes 4 GB.
- **A crash of any plug-in, on any track, ends every take**, as the engine that writes them holds
  the plug-ins. They are kept. It is the price of one engine, and #2190 should say it. Bitwig's
  sound often plays on [[34]][bitwig-plugins]. Those with plug-ins in the app lose the app. For
  long recordings (#2197) a process that only records would outlive every plug-in, at one wake-up
  a block (**guess**: Apple's 40 µs).
- **Two clocks: don't resample ourselves**, for now. On a Mac, JUCE's joined device does it. On
  Linux, ask for one device, or the system's, where PipeWire resamples between cards (**guess**, to
  be tried before it is promised). Whether Bitwig's joined device corrects drift, its guide
  doesn't say. #2190's test of two clocks is of an engine without a device, and can't show what
  the system does, so that one is by hand.
- **A loop records one file through every round**, and the clip shows the last one. Lanes of takes
  can then come without recording differently. It is what Pro Tools does.
- **A take begins on a tick**, as under [Time](#time).
- **Monitoring is heard after the track's effects and recorded before them**, which is Reaper's
  default, and answers what #2190 leaves open.

## The song

**Ours.** A folder with `project.json`, which has a version, now 9. The reader knows every
version, and refuses a newer one. Plug-in settings are a file each. Sound is copied in, once for
the same content. A save writes beside the file and renames. Autosave is one file, two seconds after
a change. Undo keeps whole songs that share what didn't change, 200 steps, and isn't saved.

**Others.**

- **Format.** A folder with the sound beside the song is what nearly all have. Text: Reaper's `.RPP`
  [[8]][reaper-guide], Ardour's XML [[107]][ardour-session-contents], LMMS [[108]][lmms-datafile].
  Zrythm's is compressed JSON [[109]][zrythm-project]. Audacity went the other way, to one database
  file, from a file and a "folder full of little audio clips" [[110]][audacity-3]. DAWproject is an open format to exchange songs in, XML in a ZIP, with
  tracks, clips, notes, automation and plug-in settings [[111]][dawproject].
- **Earlier saves.** Reaper keeps the last as `.RPP-bak`, and can keep many with their dates
  [[8]][reaper-guide]. Logic keeps ten [[102]][logic-guide]. Cubase and Pro Tools write numbered
  copies every few minutes [[112]][cubase-autosave] [[72]][pt-guide-24].
- **An older file.** Ardour copies the song before it brings it up to date
  [[86]][ardour-state]. LMMS has a list of upgrades in order, and a file's version is how many of
  them it has had [[108]][lmms-datafile]. Logic converts as it opens [[102]][logic-guide]. Audacity
  converts its old kind and leaves the old files [[110]][audacity-3].
- **Undo.** Ardour has commands, of a whole state or of what differs, and can save them
  [[113]][ardour-memento] [[107]][ardour-session-contents]. Reaper keeps its steps within a budget of
  memory, and can save them [[8]][reaper-guide]. Live's and Audacity's are gone when the song closes
  [[114]][live-files] [[115]][audacity-projects]. A knob of a plug-in is a step in Reaper, when its
  window closes. Logic and Cubase keep those in a list of their own [[102]][logic-guide]
  [[116]][cubase-mix-history]. Pro Tools only if asked [[72]][pt-guide-24].
- **A newer file.** Ardour refuses [[86]][ardour-state]. Pro Tools and Cubase open it and warn that
  things may be lost [[72]][pt-guide-24] [[117]][cubase-open].
- **A missing plug-in.** Ardour keeps a stand-in with its settings, so that saving "will not
  corrupt the session" [[118]][ardour-unknown].

**Why they differ.** Mostly they don't. Ours is the common shape, in text.

**Keep** the format, the refusal of a newer file, a missing plug-in's settings, and undo by whole
songs, which can't come apart as commands can.

**Change.** Keep earlier saves. Ours has the autosave and nothing behind the last save. A few
earlier `project.json` files in a folder of the song would do, with the settings that they name
left in place, and one more whenever a song from an older version is first saved. What clears
settings that no song names reads only the `.json` files in the song's own folder today, so it
has to read those too.

**Later.** Sound that nothing uses is never removed from a saved song, and takes that were undone
will add to it. Ardour has a folder for those [[107]][ardour-session-contents]. DAWproject is a
way in and out that one converter would give, beside #2193.

## Editing and mixing

**Ours.** A track owns its clips. A bus is both group and return. Sends come after the fader.
A sidechain hears a track after its effects and before its fader. Pan is a balance. Solo isn't
saved. A bounce is of the track before its fader, and can be undone until the song closes. There are
no fades to draw, no gain on a clip and no takes.

**Others.**

- **Sends.** Before or after the fader for each send: Reaper, Logic, Cubase, Pro Tools, Bitwig and
  Ardour [[8]][reaper-guide] [[102]][logic-guide] [[119]][cubase-sends] [[72]][pt-guide-24]
  [[105]][bitwig-guide] [[120]][ardour-aux]. Live sets it on the return [[121]][live-mixing].
- **Buses.** One kind for groups and returns in Reaper and Ardour [[8]][reaper-guide]
  [[122]][ardour-aux-vs-group].
  Kinds of their own in Live, Cubase and Bitwig [[121]][live-mixing] [[119]][cubase-sends]
  [[105]][bitwig-guide].
- **Sidechains.** Live lets each be before the effects, after them, or after the mixer
  [[94]][live-routing]. Cubase before or after the fader [[123]][cubase-sidechain].
- **Pan.** A balance by default in Reaper, Logic and Cubase [[8]][reaper-guide]
  [[102]][logic-guide] [[124]][cubase-balance]. Two pans in Pro Tools [[72]][pt-guide-24].
- **Solo.** Saved with the song in Ardour [[125]][ardour-solo], and in Reaper by a description of
  its file that users keep [[126]][reaper-chunks]. Logic, Cubase and Pro Tools can keep a track from
  being silenced by another's solo [[102]][logic-guide] [[127]][cubase-solo] [[72]][pt-guide-24].
- **Freeze.** Before the fader, with sends still live, and the instrument kept to go back to: Live,
  Logic, Cubase and Pro Tools [[128]][live-freeze] [[102]][logic-guide] [[129]][cubase-freeze]
  [[72]][pt-guide-24]. Reaper's can be taken back one at a time, later too [[8]][reaper-guide].
- **Clips.** Every region has fades in Ardour, and a gain [[130]][ardour-fades]
  [[131]][ardour-bounce]. A fade is "a property of clips" in Live [[132]][live-arrangement].

**Why they differ.** Where ours differs it is younger, not of another mind.

**Keep** the one kind of bus, as Reaper and Ardour have. Pan as a balance, as Reaper, Logic and Cubase begin with. Where
a sidechain hears, as it is why muting a kick doesn't stop the ducking. Solo that isn't saved, as it
is for listening. A bounce before the fader, as the freezes of Live, Logic, Cubase and Pro Tools are.

**Change, after 4c.** Fades, a gain and cross-fades on clips, as recorded sound is edited at its
joins. A send that can come before the fader, for a headphone mix.

**Later.** A bounce in place that can be undone after the song was closed, as a freeze can. Lanes
of takes.

## Mastering

**Ours.** An export is 32-bit floating point at the card's rate. Nothing is dithered, as nothing
needs it. The meters show the greatest sample. Sound files of another rate are changed by a
resampler of our own. #2196 adds 16 and 24 bits, FLAC and MP3.

**Others.**

- **Dither.** Only when bits are taken away, once, and last [[133]][izotope-dither]. Without it
  there is "gross distortion and noise modulation", and a triangular one of two steps from peak to
  peak makes the error a steady noise [[134]][lipshitz]. Triangular is Live's default, as the
  "least likely to create additional artifacts" [[114]][live-files]. Ardour has none, rectangular,
  triangular and shaped [[135]][ardour-export-format]. Audacity's default is shaped
  [[136]][audacity-quality]. Logic has POW-r and says to "avoid dithering the same audio signal
  multiple times" [[137]][logic-dither].
- **Loudness.** One measure everywhere, ITU-R BS.1770, which ITU lists as in its sixth edition since
  December 2026 [[138]][bs1770]. What that changed was not looked up. Broadcast asks for −23 LUFS and no more than −1 dB of true peak
  [[139]][ebu-r128]. Spotify plays at −14, and asks for −1 dB of true peak, or −2 for what is
  louder [[140]][spotify-loudness].
- **Who measures it on export.** Reaper can make a file a given loudness, and reports peak, true
  peak, loudness and range, also without writing the file [[9]][reaper-log]. Ardour the same, with
  a ceiling [[141]][ardour-export-profile]. Logic has a meter and no such export
  [[142]][logic-meters]. Live 12's notes have a true-peak limiter and no loudness
  [[143]][live-12-notes].
- **True peak.** Four times the samples at 48 kHz, through a filter, then the greatest
  [[144]][bs1770-5].
- **Rates.** Live renders at the song's rate, then changes the file's rate with the SoX resampler
  [[114]][live-files] [[145]][live-audio-facts]. Ardour and Tracktion use libsamplerate [[135]][ardour-export-format]
  [[146]][tracktion-repo]. Reaper offers r8brain [[147]][reaper-about]. Audacity uses libsoxr
  [[148]][audacity-resample].
- **The order** in Ardour: rate, then measuring, level and limiter, then bits and dither, then the
  encoder [[149]][ardour-export-graph].
- **Licences.** libebur128, which measures all of this, is MIT [[150]][libebur128]. r8brain is MIT
  [[151]][r8brain-licence], libsamplerate BSD [[152]][libsamplerate-licence], libFLAC BSD
  [[153]][flac-licence]. soxr and LAME are LGPL [[154]][soxr-licence] [[155]][lame-licence]. MP3's
  patents ran out in 2017 [[156]][mp3-fraunhofer].

**Why they differ.** They are made to finish a track. Ours stops at a file that is right.

**Keep** floating point without dither.

**Change.**

- An export says its loudness and its true peak, as Reaper's and Ardour's do. libebur128 fits our
  licence, and EBU has signals to test a meter with [[157]][ebu-3341].
- For #2196: triangular dither at 16 bits and at 24, none in floating point, and it comes last.
  At 24 the sources differ, iZotope for it and Logic sometimes against, and it is far under what
  can be heard either way, so one rule is less to get wrong. The warning for a file that is too
  loud should be of the true peak. An MP3 gets peaks from its encoder that the file before it
  doesn't have, so leave the 1 or 2 dB that Spotify asks for.
- An export at another rate, by changing the rate of the finished mix, as Ardour and Live do. It
  keeps what was heard, and needs a resampler that is good to 24 bits, which r8brain and
  libsamplerate are made to be and fit our licence. Rendering the song again at that rate needs
  none, as an export has its own copies of the plug-ins, but a synth may then sound a little
  different, so it is the second choice.

**Look again, with #2196,** at our resampler. Its tests hold it to what 16 bits can tell apart, for
a sine and for what folds back. That is right for playing, and 24 bits can tell more.

## Testing

**Ours.** The engine plays without a sound card. An export is compared with live play, sample by
sample, in blocks of several sizes. Plug-ins built to crash, hang, be late and write what they were
told. Every allocation counted. Two other makers' plug-ins in CI. Address, thread and
undefined-behaviour sanitizers, but not on tests that load a real VST3. pluginval on our own
plug-ins, at a release. No test looks for locks. No benchmarks.

**Others.**

- **Ableton** says that every version of Live renders noise, sines and sweeps and cancels them
  against the originals [[145]][live-audio-facts]. Of the others that are sold, none was found to
  say how it tests.
- **Tracktion Engine** runs its tests and benchmarks in CI, under the address and thread
  sanitizers, and publishes the benchmarks [[158]][tracktion-ci] [[159]][tracktion-bench].
- **Zrythm** has plug-ins for tests, and MIDI and sound files to compare with
  [[160]][zrythm-tests]. **Ardour** tests its parts: the engine, reading regions, loading and
  saving, tempo [[161]][ardour-tests]. **LMMS** has eight test files, none of sound
  [[162]][lmms-tests].
- **Real-time safety.** Clang 20 has a sanitizer for it: a function marked `[[clang::nonblocking]]`
  fails when it allocates, locks or makes a system call that can block [[163]][rtsan]. The same
  attribute is checked when compiling [[164]][function-effects]. Tracktion's rtcheck does it as a
  library, on Linux and in part on a Mac [[165]][rtcheck].
- **Checking plug-ins.** pluginval, at levels 1 to 10, with "5 being generally recognised as
  the lowest level for host compatibility" [[166]][pluginval]. Steinberg's validator [[167]][vst3-validator].
  clap-validator [[168]][clap-validator]. All play in blocks of many sizes, save and restore, and
  move parameters hard.
- **How close is the same.** pluginval's new test against a kept file allows one step of 16 bits
  by default, as machines differ [[169]][pluginval-accept].

**Why they differ.** Ours is ahead of what the open ones publish, in what it proves of timing. It is
behind in two things that Tracktion has: a check for locks, and benchmarks that run.

**Keep** all of it. Comparing to the sample is right within one machine.

**Change.**

- Mark what the audio thread runs as non-blocking, and run the engine's own tests under the
  real-time sanitizer, or under rtcheck if our Clang is older than 20. It finds locks and system
  calls, which counting `malloc` can't. Its authors' slides say what it misses: what no test runs,
  and a loop that spins on an atomic, such as the one where our audio thread takes its plan
  [[170]][rtsan-adc24]. They advise the compile-time check with it. One test has to go through
  JUCE's device as well, as that is where JUCE's own lock is.
- Make benchmarks of the rows in `WORKSTATION.md`, run by CI, so that a slower engine is seen.
  Tracktion keeps each run's numbers to see where they go [[171]][rowland-adc22]. Keep the slowest
  block beside the usual one, as it is the slowest that is heard.

**Measure.** Memory that the audio thread is first to touch. Each first touch of a page can wait
for the system, which is why "Real-time 101" says to lock memory or touch it beforehand
[[172]][realtime-101]. Nothing of ours counts those.

**Later.** Steinberg's validator on our own plug-ins, as it asks other things than pluginval.

## Talks

From the Audio Developer Conference. Each was read as its slides or as the conference's own
summary, which is said for each. No recording could be opened, so none of this is what was said on
stage. Talks that a section above already uses are only named here.

- **"Why You Shouldn't Write a DAW"**, Dave Rowland of Tracktion, 2023, slides
  [[75]][rowland-adc23].
  - His count for an engine alone is 1,475 days of work. Reading and writing sound files is the
    most of it, then the graph that plays, then MIDI, then the song with its undo, then hosting
    plug-ins with delay compensation. With the design, the window, testing and support it is 4,500
    days.
  - Delay compensation is "extra complicated via aux busses, extra extra complicated when
    bypassing", and a muted track or a bypassed plug-in may still have to run if it is late.
  - *For us:* the two parts that he counts as the most work, files from disk and recording, are the
    two that 4c has ahead of it. A bypassed plug-in of ours is as late as before, which is his
    second point.
- **"Optimising a Real-Time Audio Processing Library"**, Rowland, 2022, slides
  [[171]][rowland-adc22]. Benchmarks run in CI and are kept. A buffer for each node was quicker than
  sharing them: "overhead of using less memory outweighed the cache benefits". How well threads do
  "varies a lot" with the graph, so measure.
- **"Mind the Spike"**, Christian Luther, 2025, summary [[173]][luther-adc25]. The slowest block is
  a matter of statistics of extremes, and a spike can come "once in a million callbacks". It is
  why the benchmarks should keep the slowest.
- **"Fixing the One in Two Billion Audio Glitch"**, Olivier Petit and Ali Barker, 2026, summary
  [[174]][petit-adc26]. Runs of 12 hours and more found rounding, a thread of low priority holding
  up a high one, and other makers' allocators. *For us:* no test runs that long, and long
  recordings (#2197) would want one.
- **"Snapshot Testing for Audio DSP"**, Josip Cavar, 2024, and **"Testing Testing 1, 2, 3"**, Cesare
  Ferrari, 2025, slides [[175]][cavar-adc24] [[176]][ferrari-adc25]. Keep a sound and compare with it,
  take out whatever differs from run to run, and allow a tolerance. *For us:* ours compares live
  play with an export, which needs no kept file and no tolerance.
- **"Digital Audio Workstation Architecture"**, Ilias Bergström of Elk, 2024, summary
  [[177]][bergstrom-adc24], and slides that were read and have no link here. Elk's host got sends
  and returns as plug-ins inside it, at one block of latency, rather than a new graph. *For us:*
  ours are in the plan and cost no block.

Used above: "Introducing Tracktion Graph" (Rowland, 2020), "Efficient Task Scheduling in a
Multithreaded Audio Engine" (Rachel Susser of Ableton, 2025), "Using Locks in Real-Time Audio
Processing, Safely" (Timur Doumler, 2020, as his article), "Real-time 101" (Fabian Renn-Giles and
Rowland, 2019), "pluginval" (Rowland, 2018) and "LLVM's Real-Time Safety Revolution" (David
Trevelyan and Chris Apple, 2024), which followed "RADSan" at ADC23.

Also of ADC23, known by a listener's notes or by title only [[178]][wolfsound-adc23]: Alexandre Bique
on CLAP, Renn-Giles's "Real-time Confessions in C++", Petit on many channels on a real-time Linux,
Jelle Bakker on state in JUCE, and Fourier Audio on its host for plug-ins on stage. Of other
years: Rowland on undo with JUCE's ValueTrees (2017) [[179]][rowland-adc17], Sam Fischmann's "In
Praise of Loudness" (2024) [[180]][fischmann-adc24], and Renn-Giles's "A Critique of Audio Plug-In
Formats" (2024) [[181]][renn-giles-adc24].

## Not found

- Live: what it counts time in, how it spreads tracks over threads beyond those slides, how it
  recovers from a crash. Its help site refused.
- Cubase: most of its manual for disk and time. Bitwig: how it reads from disk, how sound gets to
  its plug-in processes, and whether its joined device corrects drift. Logic: how it reads from
  disk.
- How any program that is sold changes its graph while it plays. Only the open ones say.
- Numbers for what rendering ahead buys, from those who make it, and for what a process for each
  maker or each track costs. The numbers under [Plug-in safety](#plug-in-safety) are all for a
  process for each plug-in.
- How good each resampler is. The site that compares them could not be opened.
- A talk on running plug-ins in other processes, rendering ahead, dither or waveforms, by its
  title. And any recording of a talk.
- Whether PipeWire's ALSA device corrects two clocks well enough for a long take.
- LMMS, Qtractor and Zrythm have a few lines each, where their own pages said something.
- ARA was not looked at, as Studio has nothing that would use it yet. Of AES only the paper on
  dither was read, and DAFx was not searched.

[ardour-threads]: https://discourse.ardour.org/t/ardour-multitasking-question/110522
[ardour-graph]: https://github.com/Ardour/ardour/blob/master/libs/ardour/graph.cc
[tracktion-talk]: https://github.com/drowaudio/presentations/blob/master/ADC%202020%20-%20Introducing%20Tracktion%20Graph/Introducing%20Tracktion%20Graph.pdf
[tracktion-news]: https://forum.juce.com/t/tracktion-engine-1-1-update-news/47544
[tracktion-player]: https://github.com/Tracktion/tracktion_engine/blob/develop/modules/tracktion_graph/tracktion_graph/tracktion_LockFreeMultiThreadedNodePlayer.h
[logic-devices]: https://support.apple.com/guide/logicpro/audio-devices-settings-lgcpbb81aca5/mac
[pt-guide]: https://resources.avid.com/SupportFiles/PT/Pro_Tools_Reference_Guide_2026.4.pdf
[reaper-guide]: https://www.reaper.fm/userguide/ReaperUserGuide786c.pdf
[reaper-log]: https://www.reaper.fm/whatsnew.txt
[ardour-coreaudio]: https://github.com/Ardour/ardour/blob/master/libs/backends/coreaudio/coreaudio_backend.cc
[tracktion-pools]: https://github.com/Tracktion/tracktion_engine/blob/develop/modules/tracktion_graph/tracktion_graph/tracktion_NodePlayerThreadPools.h
[bitwig-43]: https://downloads.bitwig.com/stable/4.3/Release-Notes-4.3.html
[ableton-adc25]: https://audiodeveloperconference.b-cdn.net/wp-content/uploads/2025/07/ADC_2025_Talk_Final.pdf
[ardour-rcu]: https://github.com/Ardour/ardour/blob/master/libs/pbd/pbd/rcu.h
[ardour-session]: https://github.com/Ardour/ardour/blob/master/libs/ardour/session.cc
[ardour-route]: https://github.com/Ardour/ardour/blob/master/libs/ardour/route.cc
[ardour-engine]: https://github.com/Ardour/ardour/blob/master/libs/ardour/audioengine.cc
[cubase-guard-manual]: https://steinberg.help/nuendo/v13/en/cubase_nuendo/topics/optimizing/optimizing_asio_guard_c.html
[doumler-locks]: https://timur.audio/using-locks-in-real-time-audio-processing-safely
[ardour-latency-code]: https://discourse.ardour.org/t/latency-in-ardour-code/112013
[ardour-sends]: https://discourse.ardour.org/t/on-delay-compensation-recommendations-for-routing/104016
[logic-latency]: https://support.apple.com/guide/logicpro/work-with-plug-in-latencies-lgcpe11997ba/mac
[qtractor-latency]: https://www.rncbc.org/drupal/node/2406
[tracktion-sum]: https://github.com/Tracktion/tracktion_engine/blob/develop/modules/tracktion_graph/tracktion_graph/nodes/tracktion_SummingNode.h
[live-devices]: https://www.ableton.com/en/manual/working-with-instruments-and-effects/
[cubase-constrain]: https://steinberg.help/nuendo/v13/en/cubase_nuendo/topics/vst_instruments/vst_instruments_constrain_delay_compensation_c.html
[s1-setup]: https://fenderstudiopromanual.fender.com/en/Content/Setup_Topics/Set_Up_Your_Audio_Device.htm
[cubase-guard]: https://www.steinberg.help/r/details-on-asio-guard-in-cubase-and-nuendo
[logic-overload]: https://support.apple.com/en-us/108295
[live-crash]: https://help.ableton.com/hc/en-us/articles/5301568366354
[ardour-inprocess]: https://ardour.org/plugins-in-process.html
[reaper-guide-681]: https://dlx.reaper.fm/userguide/ReaperUserGuide681c.pdf
[fl-wrapper]: https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/plugins/wrapper.htm
[bitwig-plugins]: https://www.bitwig.com/userguide/latest/vst_plug-in_handling_and_options
[apple-au-silicon]: https://developer.apple.com/documentation/audiotoolbox/debugging-out-of-process-audio-units-on-apple-silicon
[logic-recover]: https://forum.juce.com/t/audio-unit-plug-in-reports-problem-to-logic/52770
[waveform-11]: https://www.prosoundweb.com/tracktion-introduces-new-waveform-11-pro-daw/
[zrythm-bridge]: https://manual.zrythm.org/en/plugins-files/plugins/plugin-window.html
[apple-auv3]: https://devstreaming-cdn.apple.com/videos/wwdc/2015/508691kyzp/508/508_audio_unit_extensions.pdf
[melda-bitwig]: https://www.kvraudio.com/forum/viewtopic.php?t=431221&start=120
[carla-bridge]: https://github.com/falkTX/Carla/blob/main/source/backend/plugin/CarlaPluginBridge.cpp
[bitwig-hang]: https://www.kvraudio.com/forum/viewtopic.php?p=8288040
[renoise-hang]: https://forum.renoise.com/t/fixed-rns-3-5-1-sandboxed-vsts-may-show-plugin-not-responding-dialog-when-browsing-patches-in-some-plugins/76612
[s1-scan]: https://support.presonus.com/hc/en-us/articles/360045185092
[ardour-scan]: https://discourse.ardour.org/t/7-1-ardour-vst-scanner/107848
[cubase-sentinel]: https://www.steinberg.help/r/plug-in-sentinel-for-cubase-9
[logic-ticks]: https://support.apple.com/guide/logicpro/aside/lgcpb9920744/mac
[ardour-types]: https://github.com/Ardour/ardour/blob/master/libs/temporal/temporal/types.h
[tracktion-time]: https://github.com/Tracktion/tracktion_engine/blob/develop/modules/tracktion_core/utilities/tracktion_Time.h
[vst3-context]: https://github.com/steinbergmedia/vst3_pluginterfaces/blob/master/vst/ivstprocesscontext.h
[clap-fixed]: https://github.com/free-audio/clap/blob/main/include/clap/fixedpoint.h
[ardour-timing]: https://ardour.org/timing.html
[ardour-time]: https://ardour.org/representing-time.html
[ardour-tempo]: https://github.com/Ardour/ardour/blob/master/libs/temporal/temporal/tempo.h
[tracktion-tempo]: https://github.com/Tracktion/tracktion_engine/blob/develop/modules/tracktion_core/utilities/tracktion_Tempo.h
[tracktion-nodeplayer]: https://github.com/Tracktion/tracktion_engine/blob/develop/modules/tracktion_engine/playback/graph/tracktion_TracktionNodePlayer.h
[logic-tempo]: https://help.apple.com/logicpro/mac/9.1.6/en/logicpro/usermanual/chapter_33_section_6.html
[vst3-params]: https://steinbergmedia.github.io/vst3_dev_portal/pages/Technical+Documentation/Parameters+Automation/Index.html
[juce-vst3-host]: https://github.com/juce-framework/JUCE/blob/master/modules/juce_audio_processors_headless/format_types/juce_VST3PluginFormatImpl.h
[tracktion-pluginnode]: https://github.com/Tracktion/tracktion_engine/blob/develop/modules/tracktion_engine/playback/graph/tracktion_PluginNode.cpp
[ardour-pigments]: https://discourse.ardour.org/t/using-automation-with-arturia-pigments-changes-pitch/106334
[logic-automation]: https://help.apple.com/logicpro/mac/9.1.6/en/logicpro/usermanual/chapter_28_section_0.html
[ardour-loop]: https://github.com/sfztools/sfizz/issues/12
[pt-ticks]: https://www.soundonsound.com/techniques/pro-tools-tick-based-audio-tracks
[pluginval-adc18]: https://github.com/drowaudio/presentations/tree/master/ADC%202018%20-%20pluginval%2C%20Yeah%2C%20but%20Why%20Validate%20Plugins
[ardour-butler]: https://github.com/Ardour/ardour/blob/master/libs/ardour/butler.cc
[ardour-diskio]: https://github.com/Ardour/ardour/blob/master/libs/ardour/disk_io.cc
[ardour-config]: https://github.com/Ardour/ardour/blob/master/libs/ardour/ardour/rc_configuration_vars.inc.h
[qtractor-buffer]: https://github.com/rncbc/qtractor/blob/master/src/qtractorAudioBuffer.cpp
[cubase-preload]: https://forums.steinberg.net/t/why-disk-preload/627938
[tracktion-cache]: https://github.com/Tracktion/tracktion_engine/blob/develop/modules/tracktion_engine/audio_files/tracktion_AudioFileCache.cpp
[pt-guide-24]: https://resources.avid.com/SupportFiles/PT/Pro_Tools_Reference_Guide_2024.10.pdf
[live-clip]: https://www.ableton.com/en/live-manual/12/clip-view/
[lmms-sample]: https://github.com/LMMS/lmms/blob/stable-1.2/src/core/SampleBuffer.cpp
[rowland-adc23]: https://github.com/drowaudio/presentations/tree/master/ADC%202023%20-%20Why%20you%20Shouldn%27t%20Write%20a%20DAW
[ardour-reader]: https://github.com/Ardour/ardour/blob/master/libs/ardour/disk_reader.cc
[ardour-ui]: https://github.com/Ardour/ardour/blob/master/gtk2_ardour/ardour_ui.cc
[tracktion-wave]: https://github.com/Tracktion/tracktion_engine/blob/develop/modules/tracktion_engine/playback/graph/tracktion_WaveNode.cpp
[ardour-export]: https://github.com/Ardour/ardour/blob/master/libs/ardour/session_export.cc
[ardour-audiosource]: https://github.com/Ardour/ardour/blob/master/libs/ardour/audiosource.cc
[reapeaks]: https://www.reaper.fm/sdk/reapeaks.txt
[audacity-blocks]: https://github.com/audacity/audacity/blob/master/au3/libraries/au3-project-file-io/SqliteSampleBlock.cpp
[ardour-writer]: https://github.com/Ardour/ardour/blob/master/libs/ardour/disk_writer.cc
[tracktion-input]: https://github.com/Tracktion/tracktion_engine/blob/develop/modules/tracktion_engine/playback/devices/tracktion_WaveInputDevice.cpp
[audacity-rec]: https://manual.audacityteam.org/man/recording_preferences.html
[ardour-state]: https://github.com/Ardour/ardour/blob/master/libs/ardour/session_state.cc
[audacity-recovery]: https://manual.audacityteam.org/man/recovery.html
[caf-spec]: https://developer.apple.com/library/archive/documentation/MusicAudio/Reference/CAFSpec/CAF_spec/CAF_spec.html
[ardour-sndfile]: https://github.com/Ardour/ardour/blob/master/libs/ardour/sndfilesource.cc
[ardour-session-config]: https://github.com/Ardour/ardour/blob/master/libs/ardour/ardour/session_configuration_vars.inc.h
[logic-caf]: https://help.apple.com/logicpro/mac/9.1.6/en/logicpro/usermanual/chapter_14_section_9.html
[ebu-3306]: https://tech.ebu.ch/docs/tech/tech3306.pdf
[ardour-latency-manual]: https://manual.ardour.org/synchronization/latency-and-latency-compensation/
[live-routing]: https://www.ableton.com/en/live-manual/12/routing-and-i-o/
[apple-aggregate]: https://support.apple.com/en-us/102171
[juce-coreaudio]: https://github.com/juce-framework/JUCE/blob/master/modules/juce_audio_devices/native/juce_CoreAudio_mac.cpp
[juce-alsa]: https://github.com/juce-framework/JUCE/blob/master/modules/juce_audio_devices/native/juce_ALSA_linux.cpp
[ardour-two-devices]: https://discourse.ardour.org/t/different-alsa-input-and-output-devices/89640
[alsa-in]: https://manpages.debian.org/testing/jackd2/alsa_in.1.en.html
[zita-ajbridge]: https://kokkinizita.linuxaudio.org/linuxaudio/zita-ajbridge-doc/quickguide.html
[bitwig-dashboard]: https://www.bitwig.com/userguide/latest/the_dashboard
[logic-guide]: https://help.apple.com/pdf/logicpromac/en_US/logic-pro-mac-user-guide.pdf
[live-comping]: https://www.ableton.com/en/manual/comping/
[cubase-record-modes]: https://www.steinberg.help/r/cubase-pro/14.0/en/cubase_nuendo/topics/recording/recording_audio_record_modes_r.html
[bitwig-guide]: https://www.bitwig.com/media/bitwig_userguide/pdf/Bitwig_Studio_User_Guide_English_XfuP7Nz.pdf
[ardour-monitoring]: https://manual.ardour.org/recording/monitoring/monitor-setup-in-ardour/
[ardour-session-contents]: https://manual.ardour.org/working-with-sessions/whats-in-a-session/
[lmms-datafile]: https://github.com/LMMS/lmms/blob/master/src/core/DataFile.cpp
[zrythm-project]: https://manual.zrythm.org/en/projects/project-structure.html
[audacity-3]: https://support.audacityteam.org/au3/additional-resources/changelog/older-versions/audacity-3.0.0/new-features-in-audacity-3.0.0
[dawproject]: https://github.com/bitwig/dawproject
[cubase-autosave]: https://www.steinberg.help/r/cubase-pro/14.0/en/cubase_nuendo/topics/project_handling/project_handling_about_the_auto_save_option_c.html
[ardour-memento]: https://github.com/Ardour/ardour/blob/master/libs/pbd/pbd/memento_command.h
[live-files]: https://www.ableton.com/en/manual/managing-files-and-sets/
[audacity-projects]: https://manual.audacityteam.org/man/audacity_projects.html
[cubase-mix-history]: https://www.steinberg.help/r/cubase-pro/14.0/en/cubase_nuendo/topics/mixconsole/mixconsole_undo_redo_parameter_c.html
[cubase-open]: https://www.steinberg.help/r/cubase-pro/14.0/en/cubase_nuendo/topics/project_handling/project_handling_opening_project_files_t.html
[ardour-unknown]: https://github.com/Ardour/ardour/blob/master/libs/ardour/ardour/unknown_processor.h
[cubase-sends]: https://www.steinberg.help/r/cubase-pro/14.0/en/cubase_nuendo/topics/audio_effects/audio_effects_send_effects_fx_channel_tracks_pre_post_fader_sends_c.html
[ardour-aux]: https://manual.ardour.org/signal-routing/aux-sends/
[live-mixing]: https://www.ableton.com/en/manual/mixing/
[ardour-aux-vs-group]: https://manual.ardour.org/signal-routing/comparing-aux-sends-and-subgroups/
[cubase-sidechain]: https://www.steinberg.help/r/cubase-pro/14.0/en/cubase_nuendo/topics/audio_effects/audio_effects_side_chain_input_setup_r.html
[cubase-balance]: https://www.steinberg.help/r/cubase-pro/14.0/en/cubase_nuendo/topics/mixconsole/mixconsole_stereo_balance_panner_c.html
[ardour-solo]: https://github.com/Ardour/ardour/blob/master/libs/ardour/solo_control.cc
[reaper-chunks]: https://github.com/ReaTeam/Doc/blob/master/State%20Chunk%20Definitions
[cubase-solo]: https://www.steinberg.help/r/cubase-pro/14.0/en/cubase_nuendo/topics/mixconsole/mixconsole_using_solo_and_mute_c.html
[live-freeze]: https://www.ableton.com/en/manual/computer-audio-resources-and-strategies/
[cubase-freeze]: https://www.steinberg.help/r/cubase-pro/14.0/en/cubase_nuendo/topics/audio_effects/audio_effects_insert_effects_freezing_t.html
[ardour-fades]: https://manual.ardour.org/editing-and-arranging/create-region-fades-and-crossfades/
[ardour-bounce]: https://manual.ardour.org/exporting/bouncing-regions/
[live-arrangement]: https://www.ableton.com/en/manual/arrangement-view/
[izotope-dither]: https://www.izotope.com/en/learn/what-is-dithering-in-audio.html
[lipshitz]: https://hajim.rochester.edu/ece/sites/zduan/teaching/ece472/reading/Lipshitz_1992.pdf
[ardour-export-format]: https://github.com/Ardour/ardour/blob/master/libs/ardour/ardour/export_format_base.h
[audacity-quality]: https://manual.audacityteam.org/man/quality_preferences.html
[logic-dither]: https://support.apple.com/guide/logicpro/about-dithering-algorithms-lgcp44da971f/mac
[bs1770]: https://www.itu.int/rec/R-REC-BS.1770
[ebu-r128]: https://tech.ebu.ch/docs/r/r128.pdf
[spotify-loudness]: https://support.spotify.com/us/artists/article/loudness-normalization/
[ardour-export-profile]: https://manual.ardour.org/exporting/edit-export-format-profile/
[logic-meters]: https://support.apple.com/guide/logicpro/level-and-loudness-meters-lgcef24f3f21/mac
[live-12-notes]: https://www.ableton.com/en/release-notes/live-12/
[bs1770-5]: https://www.itu.int/dms_pubrec/itu-r/rec/bs/R-REC-BS.1770-5-202311-S!!PDF-E.pdf
[live-audio-facts]: https://www.ableton.com/en/manual/audio-fact-sheet/
[tracktion-repo]: https://github.com/Tracktion/tracktion_engine
[reaper-about]: https://www.reaper.fm/about.php
[audacity-resample]: https://github.com/audacity/audacity/blob/Audacity-3.7.0/libraries/lib-math/Resample.cpp
[ardour-export-graph]: https://github.com/Ardour/ardour/blob/master/libs/ardour/export_graph_builder.cc
[libebur128]: https://github.com/jiixyj/libebur128
[r8brain-licence]: https://github.com/avaneev/r8brain-free-src/blob/master/LICENSE
[libsamplerate-licence]: https://github.com/libsndfile/libsamplerate/blob/master/COPYING
[flac-licence]: https://xiph.org/flac/license.html
[soxr-licence]: https://github.com/chirlu/soxr/blob/master/LICENCE
[lame-licence]: https://metadata.ftp-master.debian.org/changelogs/main/l/lame/unstable_copyright
[mp3-fraunhofer]: https://www.iis.fraunhofer.de/en/ff/amm/consumer-electronics/mp3.html
[ebu-3341]: https://tech.ebu.ch/docs/tech/tech3341.pdf
[tracktion-ci]: https://github.com/Tracktion/tracktion_engine/blob/develop/.github/workflows/build.yaml
[tracktion-bench]: https://tracktion.github.io/tracktion_engine/benchmarks.html
[zrythm-tests]: https://github.com/zrythm/zrythm/tree/master/tests
[ardour-tests]: https://github.com/Ardour/ardour/tree/master/libs/ardour/test
[lmms-tests]: https://github.com/LMMS/lmms/blob/master/tests/CMakeLists.txt
[rtsan]: https://clang.llvm.org/docs/RealtimeSanitizer.html
[function-effects]: https://clang.llvm.org/docs/FunctionEffectAnalysis.html
[rtcheck]: https://github.com/Tracktion/rtcheck
[pluginval]: https://github.com/Tracktion/pluginval
[vst3-validator]: https://steinbergmedia.github.io/vst3_dev_portal/pages/What+is+the+VST+3+SDK/Validator.html
[clap-validator]: https://github.com/free-audio/clap-validator
[pluginval-accept]: https://github.com/Tracktion/pluginval/blob/develop/docs/Acceptance%20testing.md
[rtsan-adc24]: https://audiodeveloperconference.b-cdn.net/wp-content/uploads/2024/11/RTSAN-PRESENTATION-ADC-BOUNCE-2024-1.pdf
[rowland-adc22]: https://github.com/drowaudio/presentations/tree/master/ADC%202022%20-%20Optomising%20a%20Real-time%20Audio%20Processing%20Library
[realtime-101]: https://github.com/drowaudio/presentations/tree/master/ADC%202019%20-%20Real-time%20101
[luther-adc25]: https://conference.audio.dev/session/2025/mind-the-spike/
[petit-adc26]: https://conference.audio.dev/session/2026/fixing-the-one-in-two-billion-audio-glitch/
[cavar-adc24]: https://audiodeveloperconference.b-cdn.net/wp-content/uploads/2024/10/snapshot-testing-audio-dsp.pdf
[ferrari-adc25]: https://audiodeveloperconference.b-cdn.net/wp-content/uploads/2025/07/Testing-123.pdf
[bergstrom-adc24]: https://conference.audio.dev/session/2024/digital-audio-workstation-architecture-evaluation-and-evolution/
[wolfsound-adc23]: https://thewolfsound.com/top-10-audio-developer-conference-2023-talks/
[rowland-adc17]: https://github.com/drowaudio/presentations/tree/master/ADC%202017%20-%20Using%20JUCE%20ValueTrees%20and%20Modern%20C%2B%2B%20to%20Build%20Large%20Scale%20Applications
[fischmann-adc24]: https://downloads.musikhack.com/Papers/InPraiseOfLoudness.pdf
[renn-giles-adc24]: https://conference.audio.dev/session/2024/a-critique-of-audio-plug-in-formats-vst-au-aax-juce-and-beyond/
