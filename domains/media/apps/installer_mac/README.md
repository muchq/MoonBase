# MuchQ Installer

A Mac app that installs, updates and removes MuchQ plug-ins
([#2039](https://github.com/muchq/MoonBase/issues/2039)).

[Download MuchQ Installer 1.0.1](https://github.com/muchq/MoonBase/releases/tag/installer_mac-v1.0.1)
(`MuchQ-Installer-1.0.1.zip` under **Assets**), for macOS 26 or later on Apple silicon. Unzip it, move
MuchQ Installer to your Applications folder, and open it. To update the app itself, download it again.

[RELEASE.md](../../libs/audio/docs/RELEASE.md) says how it is released.

- **The list is GitHub Releases.** `Installer.releases()` reads it, and `plugins(from:on:copies:)` picks what the
  stable or beta channel offers. A new plug-in is listed without a change here, on a plain page until the
  next release of this app has its poster.
  GitHub limits anonymous requests by address, so on a shared one, like CI's, set `GITHUB_TOKEN`.
- **Each plug-in's page is its About.** `copy-posters` takes the picture, line and colours from its
  `docs/poster.*`, which `poster_checks.cc` keeps up to date and readable.
- **It installs from the released `.pkg`,** into the same folder the package uses.
- **Nothing is replaced until the new bundles are checked:** signed by our team, notarized, and the plug-in
  and version they were offered as. The two formats are then swapped in together, or neither is.
- **Someone else's bundle is left alone,** even if it has the name of one of our plug-ins. Its bundle ID
  decides, so our own unreleased builds can be updated.
- **The list itself isn't signed.** Someone who could change it could hide an update, or offer a first-time
  player an old release or a beta. They couldn't install something we didn't sign.

```sh
swift test        # on a Mac; one test downloads Moono 1.0.0
./build-app out   # out/MuchQ Installer.app
```
