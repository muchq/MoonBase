# Moonroof

A look-ahead limiter for the end of a mix. Pull the threshold down and it gets louder,
without going over the ceiling.

![A loud beat being limited](docs/limiting.png)

```sh
bazel test //domains/media/apps/moonroof/...
bazel build --remote_download_outputs=toplevel //domains/media/apps/moonroof:Moonroof_vst3    # Linux
bazel build --remote_download_outputs=toplevel //domains/media/apps/moonroof:Moonroof_macos   # both macOS bundles
```

[Moono's README](../moono/README.md) says how to install a bundle, what the presets do
and how JUCE is licensed. Moonroof's presets are in a folder of the same kind, named
`Moonroof`.

## Controls

- **Threshold:** whatever is this loud comes out at the ceiling. Everything quieter
  gets the same boost, and nothing else happens to it.
- **Ceiling:** the most that comes out. It starts at -1 dB, where streaming services
  want it.
- **Release:** how it lets go. **Auto** is fast after a hit and slow under a held
  sound, so a bass note stays clean. **Manual** takes a time: how long until 90% of the
  reduction is gone. Short times distort bass.

In the window, mist from below is the level coming out, and what hangs from the top is
how far it was turned down, over the last four seconds. The number is the most in the last
second.

## Limits

- **No sample goes over the ceiling,** whatever comes in.
- **Between samples** the ceiling holds to within 0.05 dB by a meter finer than the
  streaming services'. White noise up to half the sample rate can go 0.25 dB over.
- **It adds 2.7 ms** at 48 kHz, which the host is told: 2 to see peaks coming, and the
  rest to see between samples.
- **Both sides turn down alike,** so the stereo picture stays put.
- There is no dither or noise shaping for exporting to 16 bits.

The sound is [`limiter.h`](../../libs/audio/dsp/limiter.h), without any JUCE.
