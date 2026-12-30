# Engine

Plays plug-ins, for any app that wants to. The first is the
[music workstation](../../docs/WORKSTATION.md), whose plan says what comes next.

- **`scanner`**: opens each plug-in in a process of its own, so one that crashes or hangs is
  skipped and the rest still load. `scan_plugin` is that process.
- **`finder`**: lists the plug-ins in some folders. It remembers them, so only new and changed ones
  are opened the next time.
- **`engine`**: plays plug-ins in a process of its own, for the app. When one crashes or hangs, it
  starts again and loads the rest with their latest settings, and that one stays off.
- **`server`**: what that process does. The program that calls it opens the sound.
- **`loader`**: gets a plug-in ready to play, so that its first notes don't allocate.

It uses JUCE and nothing else in this repo.
