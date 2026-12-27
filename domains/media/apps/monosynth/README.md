# Monosynth

A one-voice subtractive synth plug-in: VST3 on Linux x86_64, VST3 and Audio Unit
on macOS 26 or later with Apple silicon. It works in Ableton Live 12, and the
Audio Unit passes `auval`; both are checked by hand, since CI only builds the
macOS bundles. Built on JUCE 9 through
[rules_juce](https://github.com/muchq/rules_juce).

![The editor as it opens](docs/initial.png)
![A resonant square with a slower envelope](docs/resonant.png)

```sh
bazel test //domains/media/apps/monosynth/...
bazel build --remote_download_outputs=toplevel //domains/media/apps/monosynth:Monosynth_vst3   # Linux
bazel build --remote_download_outputs=toplevel //domains/media/apps/monosynth:macos            # both macOS bundles
```

To play it, copy the bundle out of `bazel-bin/domains/media/apps/monosynth/`:

- **Linux:** `Monosynth.vst3` to `~/.vst3`.
- **macOS:** from `macos/`, `Monosynth.vst3` to `~/Library/Audio/Plug-Ins/VST3` and
  `Monosynth.component` to `~/Library/Audio/Plug-Ins/Components`. Use `cp -RL`, then
  `chmod -R u+w` and `codesign --force --sign -` on each copy.

## Sound

Saw, square or triangle, into a 12 dB per octave low-pass, into one envelope
that shapes both loudness and, through **Sweep**, the filter.

- The newest held note plays. Releasing it returns to the one before.
- Overlapping notes are legato: the pitch glides and the envelope carries on.
- The pitch wheel bends two semitones. The sustain pedal does nothing yet.

Drag the sun to set the filter: sideways for cutoff, up for resonance.
Double-click it, or any knob, to put it back.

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

Monosynth's own code is Apache-2.0, like the rest of this repo. JUCE is not:

- **Our builds** use JUCE 9 under the free Starter tier of its
  [commercial license](https://juce.com/legal/juce-9-licence/). For an individual
  it allows up to $20,000 of revenue or funding from JUCE-based work in any 12
  months. Past that, move to a paid tier or stop distributing.
- **Your own builds** need your own choice: JUCE's commercial license or AGPL-3.
- **No GPL or AGPL dependencies.** The commercial license forbids anything that
  would put JUCE under terms like those.

A released build also needs the notices for what is compiled in: Inter (SIL Open
Font License) and JUCE's own dependencies, which its `JUCE.spdx.json` lists.
