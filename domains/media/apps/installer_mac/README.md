# MuchQ Installer

A Mac app that installs, updates and removes MuchQ plug-ins and MuchQ Studio
([#2039](https://github.com/muchq/MoonBase/issues/2039)).

![Choosing what to install](docs/formats.png)
![Installing everything](docs/all.png)
![An installed synth, with its app](docs/app.png)
![MuchQ Studio, which has to be closed to be removed](docs/studio-open.png)
![An update for the installer itself](docs/update.png)

[Download MuchQ Installer 1.5.0](https://github.com/muchq/MoonBase/releases/tag/installer_mac-v1.5.0)
(`MuchQ-Installer-1.5.0.dmg` under **Assets**), for macOS 26 or later on Apple silicon. Open it, drag
MuchQ Installer to Applications, and open it from there. It offers its own updates from then on.

![The disk image, open](docs/disk-image.png)

For a Mac that is never online, one [offline package](https://github.com/muchq/MoonBase/releases?q=offline&expanded=true) has every plug-in.

[RELEASE.md](../../libs/audio/docs/RELEASE.md) says how it is released.

- **The list is GitHub Releases.** `Installer.catalog()` reads it, and `plugins(from:on:copies:)` picks what the
  stable or beta channel offers. A new plug-in is listed without a change here, on a plain page until the
  next release of this app has its poster.
  GitHub limits anonymous requests by address, so on a shared one, like CI's, set `GITHUB_TOKEN`.
- **It is an instrument if its newest version has an app,** on either channel, and an effect if not.
  `scripts/publish-plugin` holds every release to that.
- **MuchQ Studio is an app, and no plug-in.** It is listed first, whatever formats are chosen, and Install All
  leaves it out. Until it has a stable version, both channels offer its betas. It has to be closed to be changed, as
  it runs itself again as its engine and to export.
- **Each plug-in's page is its About.** `copy-posters` takes the picture, words and colours from its
  `docs/poster.*`, which `poster_checks.cc` keeps up to date and readable. `about` there says what the plug-in is
  and does, and is written by hand.
- **One choice covers every plug-in:** VST3, Audio Unit, app, or any of them together. It starts as the first
  two. Changing it changes nothing that is installed, and an update keeps to the formats that are there or chosen.
- **It installs from the released files:** the plug-ins from the `.pkg`, into the same folder the package uses, and
  the app from its `.zip`, into `~/Applications`. An app of ours already in `/Applications` is updated there, if
  the player can change it.
- **Nothing is replaced until the new bundles are checked:** signed by our team, notarized, and the plug-in
  and version they were offered as. The formats are then swapped in together, or none is.
- **It updates itself the same way,** from its own releases on the chosen channel, then opens the new version and
  quits. It also refuses one that this macOS is too old for, which couldn't open to put itself right. macOS makes
  an app opened from Downloads read-only, so it asks to be moved first.
- **Players get a disk image,** and the app updates itself from a `.zip` of the same app. `disk-image/lay-out`
  makes what the image's window looks like, and `scripts/plugin-package` puts the image together.
- **Someone else's bundle is left alone,** even if it has the name of one of our plug-ins. Its bundle ID
  decides, so our own unreleased builds can be updated.
- **The list itself isn't signed.** Someone who could change it could hide an update, or offer a first-time
  player an old release or a beta. They couldn't install something we didn't sign.

```sh
swift test        # on a Mac; one test downloads Moono 1.0.0
./build-app out   # out/MuchQ Installer.app
```
