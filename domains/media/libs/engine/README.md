# Engine

Plays plug-ins, for any app that wants to. The first is the
[music workstation](../../docs/WORKSTATION.md), whose plan says what comes next. The
[synths' own apps](../audio/app) use its output and keyboards.

- **`scanner`**: opens each plug-in in a process of its own, so one that crashes or hangs is
  skipped and the rest still load.
- **`finder`**: lists the plug-ins in some folders, and says how far it is. It opens several at once,
  and remembers each as soon as it is found, so only new and changed ones are opened the next time.
- **`engine`**: plays plug-ins in a process of its own, for the app. When one crashes or hangs, it
  starts again and loads the rest with their latest settings, and that one stays off. It shows the
  plug-ins' own windows too, and says which keys are typed in one that has no use for them.
- **`timeline`**: what a song is made of, for the engine: notes, tempo changes, time signatures and
  a loop. The engine plays them on their exact sample, with a metronome and a count-in if asked, and
  goes on from the same place after a crash. Wherever it is started, and each time that it goes
  round, it plays the notes that are held there too, from there on. It tells the app what was played
  by hand meanwhile, and where in the song that was heard.
- **`sound`**: a piece of a WAV or AIFF file in a song, for a track without a plug-in. It plays on its
  exact sample, as fast as it was recorded, and where it is cut or the song jumps nothing clicks. It can
  go round without a gap. Another thread than the one that plays reads the files.
- **`long_sound`**: one that is too long to hold in memory, so only what will soon be heard is there.
- **`mix`**: how each track goes into the mix, and the mix itself. It can change while the song plays without a click, and
  each track has a meter.
- **`curve`**: how volume, pan and a plug-in's parameters change by themselves as the song plays, on
  their sample whatever the block. The outputs of other plug-ins can add to that.
- **`chain`**: the effects that a track, a bus or the whole mix goes through, what their sidechains
  hear, and where the sound goes next. All of it can change while the song plays without a click, and
  what is late stays in time with the rest, by a **`delay`**.
- **`exporter`**: writes a song to WAV files, in another process with its own copies of the plug-ins.
  The sound that plays goes on meanwhile, whatever happens there. **`render`** is what it does, with
  the same code that plays live, so the samples are the same.
- **`server`**: what the engine's process does. It has the sound output and the keyboards too, so a key
  that is pressed never waits for the app.
- **`helper`**: what the app's own program calls first, so that it can be all of those processes.
- **`audio_out`**: plays through the output that the player chose, or the system's while that is
  gone.
- **`midi_in`**: plays one instrument from every keyboard at once, plugged in at any time.
- **`loader`**: gets a plug-in ready to play, so that its first notes don't allocate.

It uses JUCE and nothing else in this repo.

Its tests open windows on a virtual screen, so they need Xvfb and the library that presses keys: `apt install xvfb libxtst6`.
