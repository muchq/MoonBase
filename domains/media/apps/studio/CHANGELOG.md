# MuchQ Studio

## 0.16.0

- **A light look.** Studio follows the system, or is always light or dark: Settings > Appearance.

## 0.15.0

- **A pencil in the piano roll**: a click adds a note, and a drag sets its length. Switch with the keys
  above the notes, or **B**.

## 0.14.0

- **A new look**: plain grays from edge to edge, so that the song stands out.
- **Meters are green, yellow near full scale and red over it.** Faders have caps.
- The notes in the piano roll have the colour of their track.
- **View > Show Piano** shows the piano, which is hidden at first. The computer's keys play either way.
- The meter under CPU is of the CPU. The level of the song is on Main.
- Settings is in the menus, and a click on CPU.

## 0.13.1

- **Plug-in menus are by publisher.**
- The CPU meter is no wider than its numbers.

## 0.13.0

- **Long sound files play from disk**, so they take little memory and can be up to a day long. If the
  disk is too slow, what it misses is silent and the bar says so. An export waits for it.
- Songs with a file of more than an hour don't open in earlier versions.

## 0.12.0

- **Bounce a track to audio**, with its instrument and effects: right-click it, or use the Track menu.
  Its volume, pan and sends stay as they are, so the mix sounds the same.
- **Bounce in Place** turns the track itself into audio. **Bounce to New Track** keeps the old one,
  muted, to go back to at any time.
- **Bounce Clip to New Track** moves one clip to a track of its own, as audio. It is in the clip's menu
  and the Edit menu.
- Undo brings back the notes, the instrument and the effects with their settings.

## 0.11.0

- **Audio tracks.** Drop WAV or AIFF files on the song, or choose File > Import Audio, Shift-Cmd-I or
  Shift-Ctrl-I on Linux. On an audio track they go where you drop them, and anywhere else each gets a
  track. They have effects, sends and automation like any other.
- **Their clips show their waveform.** Move them, and drag either end to cut them. Past the end of the
  file they loop, without a gap.
- **Split a clip** at the playhead with Cmd-B, or Ctrl-B on Linux, or where you right-click it. Clips of
  notes too, and those can now be cut at their start.
- A song keeps its own copies of its sound files, so it can be moved. If one goes missing, Studio says
  which, plays it once it is back, and asks before it exports without it.
- Songs saved by this version don't open in earlier ones.

## 0.10.0

- **Faders have a scale in decibels**, which the meter beside it shares.
- **Each strip says its peak**, at the right under the fader. It is red over 0 dB. A click on any of them
  starts them all again, and so does Play.

## 0.9.0

- **The mixer opens under the arrangement.** One key at the top left opens and closes it, as does
  Shift-Cmd-M, or Shift-Ctrl-M on Linux. The arrow beside it gives the mixer the whole height, as
  before.
- Drag the line between them to make either higher. Studio remembers that, and whether it was open.

## 0.8.0

- **The first scan for plug-ins is faster**: it opens up to eight at once.
- **The first time, a window says how far the scan is.** Continue in Background closes it. Each plug-in is
  in the menus as soon as it is found, and how far it is stays at the right under the song.
- **A scan that was interrupted goes on** from where it was, even after a crash.
- A plug-in that breaks while others are being scanned is tried again alone before it is skipped.

## 0.7.0

- **Choose an instrument on its track**, in a slot under the track's name. A click opens the plug-in, or
  the list if there is none. A right-click has Replace. "+ Add Track" opens the list too, if you have any.
- **Its effects are beside that**, under FX, which says how many there are and lists them.
- **Plug-ins in the mixer.** Each strip has a slot for its instrument and for each effect, and one to add
  another. If there are many they scroll, and the sends stay in sight.
- **Undo and Redo work in a plug-in's window**, by their keys, right after you turn a knob there. On a
  Mac a plug-in that has its own undo uses that. On Linux it is always Studio's.
- **No more panel for the chosen track.** Its plug-ins are on the track, in the mixer and over the piano
  roll. How it is doing is in a line under the song.
- An effect's menu says Move Earlier and Move Later, where it said Left and Right.
- Return at "Recover unsaved changes?" recovers them. It discarded them, and at "Already exists. Replace
  it?" it replaced.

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
