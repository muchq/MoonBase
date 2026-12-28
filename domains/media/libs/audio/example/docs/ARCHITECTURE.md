# Inside Example

The smallest whole synth, to copy from. `synth_plugin`, in [`synth.bzl`](../../synth.bzl), fails a
synth without a page like this one. [How the synths fit together](../../docs/ARCHITECTURE.md) has the rest.

```mermaid
flowchart TB
  pitch["Note, bend, Pitch"] --> wave["Wave"] --> limit["Soft limit"] --> envelope["× envelope × velocity × Level"] --> out["Out"]
  envelope -.->|"Strike"| pitch
```

It has one voice, for whichever held note is newest, and it is all in
[`example.cc`](../example.cc). A real synth keeps its engine in a library of its own, so that tests
can play it without JUCE.
