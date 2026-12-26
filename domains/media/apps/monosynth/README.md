# Monosynth

A one-voice subtractive synth plug-in: VST3 on Linux x86_64 and macOS, Audio Unit
on macOS. Nobody has loaded the macOS bundles on a Mac yet; CI only builds them.
 Built on JUCE 9 through [rules_juce](https://github.com/muchq/rules_juce).

![The editor as it opens](docs/initial.png)
![A resonant square with a slower envelope](docs/resonant.png)

```sh
bazel test //domains/media/apps/monosynth/...
bazel build --remote_download_outputs=toplevel //domains/media/apps/monosynth:Monosynth_vst3
bazel build --remote_download_outputs=toplevel //domains/media/apps/monosynth:Monosynth_au   # macOS
```

To play it, copy the bundle from `bazel-bin/domains/media/apps/monosynth/` to
`~/.vst3` on Linux. On macOS the folders are `~/Library/Audio/Plug-Ins/VST3` and
`~/Library/Audio/Plug-Ins/Components`, and the copy needs
`chmod -R u+w` and `codesign --force --sign -` first.

## Sound

Saw, square or triangle, into a 12 dB per octave low-pass, into one envelope
that shapes both loudness and, through **Sweep**, the filter.

- The newest held note plays. Releasing it returns to the one before.
- Overlapping notes are legato: the pitch glides and the envelope carries on.
- The pitch wheel bends two semitones. The sustain pedal does nothing yet.

`voice.h` is the whole engine and has no JUCE in it.

## Visual language

Dusk over hills, shared with [TippyCasts](../podcasts_ios/README.md). Every
colour is in `look.h`. `editor_test.cc` enforces the rules marked ✓.

- ✓ **Peach is what the player set.** Nothing else is warm. The sun counts: it is
  the cutoff, and it is always up.
- **The picture is the sound.** The near hills are the filter's response, the far
  hills sketch the envelope, and the sun climbs with resonance. No decoration.
- **One control, one shape.** Name above in paper, control, reading below in haze.
- ✓ **One typeface**, bundled so every host draws the same, in one weight and size.
- ✓ **An 8-pixel grid**, for every control's edges.

The editor test leaves pictures of the editor in its `test.outputs`.

## Licensing

JUCE 9 is AGPL-3 or commercial, and it is linked in. Settle which applies before
distributing a build. Inter is under the SIL Open Font License.
