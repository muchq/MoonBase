# Engine

Plays plug-ins, for any app that wants to. The first is the
[music workstation](../../docs/WORKSTATION.md), whose plan says what comes next.

- **`scanner`**: opens each plug-in in a process of its own, so one that crashes or hangs is
  skipped and the rest still load. `scan_plugin` is that process.
- **`loader`**: gets a plug-in ready to play, so that its first notes don't allocate.

It uses JUCE and nothing else in this repo.
