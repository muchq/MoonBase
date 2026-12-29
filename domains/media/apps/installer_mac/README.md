# MuchQ Installer

The core of a Mac app that will install, update and remove MuchQ plug-ins
([#2039](https://github.com/muchq/MoonBase/issues/2039)). It has no window yet.

- **The list is GitHub Releases.** `Installer.releases()` reads it, and `plugins(from:on:)` picks what the
  stable or beta channel offers. A new plug-in needs no change here.
- **It installs from the released `.pkg`,** into the same folder the package uses.
- **Nothing is replaced until the new bundles are checked:** signed by our team, notarized, and the plug-in
  and version they were offered as. The two formats are then swapped in together, or neither is.
- **A bundle that isn't ours is left alone,** even if it has the name of one of our plug-ins.

```sh
swift test   # on a Mac; one test downloads Moono 1.0.0
```
