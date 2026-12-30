# Magpie

A sampler: drop a recording on it and play it across the keyboard, eight notes at a time, through a
filter, a drive, an echo and a reverb. Until you do, it plays something shiny of its own.

![A looped recording, with the magpie walking along it](docs/looped.png)

It isn't released yet. To build it:

```sh
bazel test //domains/media/apps/magpie/...
bazel build --remote_download_outputs=toplevel //domains/media/apps/magpie:Magpie_vst3    # Linux
bazel build --remote_download_outputs=toplevel //domains/media/apps/magpie:Magpie_macos   # the macOS bundles
```

[Moono's README](../moono/README.md) says how to install a bundle and what the presets and the dice
do. Magpie is an app of its own too, `//domains/media/apps/magpie`.

## Recordings

- **Drop a file anywhere on the window**, or open one with the folder key. The × goes back to the
  shiny thing.
- **WAV and AIFF**, of 8 to 32 bits or floats, up to a minute and 32 MB. Of more channels than two,
  it plays the first two. Anything else is refused, with the reason under the wave, and the last
  recording stays.
- **A quiet one is turned up** to full level, by up to 40 dB.
- **A new one starts untrimmed**, with Tune, Start, End and Loop Start back where they began.
- **The project keeps the recording itself**, not where it was. So it can't go missing, and the
  project opens on another computer. It also makes the project a third bigger than the file. Your
  own presets keep it too. Going to another recording can't be undone in Magpie.
- **The built-in sounds leave your recording as it is**, with its Tune and markers. They are things
  to do to it. A preset of your own that you saved without a recording is one too.
- **The dice do the same**, and leave Loop alone as well.

## Sound

- **Middle C plays the recording as it is.** Other keys play it faster or slower, so it gets shorter
  as it gets higher. **Tune** moves all of them, up to four octaves either way.
- **Start** and **End** are where a note begins and stops. **Loop** goes back from the end to
  **Loop Start** for as long as the note lasts. The loop fades into itself, so it doesn't click, over
  up to 30 ms before Loop Start. With Loop Start at 0% there is nothing there to fade from.
- **Eight notes.** Each starts as if from silence. One more takes over the voice released longest
  ago, or else the one held longest.
- **The filter, the drive and the envelope** are each note's own, so a driven chord doesn't distort
  between its notes. At 0 dB the drive does nothing.
- **The echo** can keep to the song. **The reverb** is [Belfry's](../belfry/README.md), without its
  bats, and hears the echo as well. Both come after all the notes, and go on after the last one.

## Routing

Drag Envelope, Velocity or Mod Wheel onto Tune, Cutoff, Resonance or Level, or drag one of the marks
by it. Each note has its own envelope and velocity, and they share the wheel.

## Code

[Inside Magpie](docs/ARCHITECTURE.md) draws the engine and how a recording gets to it, and [how the
synths fit together](../../libs/audio/docs/ARCHITECTURE.md) says where to start on a change.
