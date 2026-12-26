# Monosynth

A one-voice subtractive synth plug-in: VST3 on Linux and macOS, Audio Unit on
macOS. Built on JUCE 9 through [rules_juce](https://github.com/muchq/rules_juce).

![The editor](docs/initial.png)

```sh
bazel test //domains/media/apps/monosynth/...
bazel build //domains/media/apps/monosynth:Monosynth_vst3
bazel build //domains/media/apps/monosynth:Monosynth_au   # macOS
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

Dusk over hills, shared with [TippyCasts](../podcasts_ios/README.md). `look.h`
holds every colour and size; `editor_test.cc` enforces the rules.

- **Peach is what the player set.** Nothing else is warm. The sun counts: it is
  the cutoff.
- **The picture is the sound.** The near hills are the filter's response, the far
  hills are the envelope, and the sun climbs with resonance. No decoration.
- **One control, one shape.** Name above in paper, control, reading below in haze.
- **One typeface, one weight, two sizes**, bundled so every host draws the same.
- **An 8-pixel grid**, for every edge.

The editor test leaves pictures of the editor in its `test.outputs`.

## Licensing

JUCE 9 is AGPL-3 or commercial, and it is linked in. Settle which applies before
distributing a build. Inter is under the SIL Open Font License.
