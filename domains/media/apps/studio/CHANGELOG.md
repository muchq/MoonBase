# MuchQ Studio

## 0.7.0

- **Choose an instrument on its track.** It is a slot under the track's name: a click opens the plug-in, or
  the list if there is none, and a right-click replaces it. "+ Add Track" opens the list too.
- **Its effects are beside that**, under FX, which says how many there are.
- **Plug-ins in the mixer.** Each strip has its instrument and effects, with a slot to add another.
- **No more panel for the chosen track**, as all that it had is now on the tracks and the strips. How that
  track is doing is in a line under the song.
- An effect's menu says Move Earlier and Move Later, where it said Left and Right.

## 0.6.0

- **Undo and Redo cover presets and knobs** in the windows of plug-ins, in order with everything else.
  A drag is one step. Before, Undo went past them to the last edit of the song.

## 0.5.0

In the piano roll:

- **A double-click adds a note**, where a click did. Keep the second click down and drag for a longer
  one. Dragging over empty space now selects notes, and Shift adds to them.
- Cut, copy, paste and duplicate notes, with the usual keys or a right-click. They paste at the song's
  line, in any clip. Alt-drag copies notes too, and on Linux so does Ctrl-drag.
- The arrow keys move notes by a grid step or a semitone, or by an octave with Shift. Escape selects
  none.
- Delete and Select All for notes are in the Edit menu, where they were in the Notes menu. Duplicate
  there is for notes too.

## 0.4.0

- A mixer, beside the tracks: a strip for each, with its output, a knob for each bus that it can send
  to, pan, a fader with a meter, mute and solo. Click **Mixer** over the tracks, or choose it in the
  View menu.
- A send is heard as you turn it. All the way down, it sends nothing.
- Right-click a track for its output, a send to a new bus, or to use it as a modulator. These were
  under the tracks. The last two are in the Track menu as well.

## 0.3.0

- One bar at the top, as in other editors: tempo, tap tempo, time signature, transport, the place in
  bars and in minutes, the loop's start and length, CPU use, and the main level. Type the numbers or
  drag them.
- The chosen track's instrument, effects and output are in a row under the tracks. Click a plug-in to
  open its editor, or its arrow for more. Click the main track for its effects.
- Switch off the computer's keys, so that letters play no notes.
- A light shows when a MIDI keyboard sends something.

## 0.2.0

- Right-click a track or a clip for a menu: rename, group, duplicate, delete, or add a clip or a track.
  Double-click a track's name to change it.
- **Open Recent** in the File menu has the last ten songs.
- Your computer's keys play notes while a plug-in's window is in front, and the space bar plays the
  song. On Linux, that is until you click in the plug-in.
- Drag the tempo up or down, finely with Shift. Or click it and type, and it no longer jumps.
- The main track, which was the master, has a meter. Hover over A, M or S to see what it does.

## 0.1.0

- The first beta. Tracks that play any VST3 instrument, with effects on each and on the master. Record
  notes from a MIDI keyboard or your computer's, or draw them in the piano roll. Loop, mix, send to
  buses, and move any knob with a curve or another plug-in. Export the song, or each track.
- There is no audio recording or importing yet.
- A plug-in that crashes is turned off, and the rest of Studio keeps going. Restart it, or bypass it.
  Work that you haven't saved is there when you come back.
