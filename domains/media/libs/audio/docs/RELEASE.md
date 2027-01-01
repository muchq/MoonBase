# Releasing a plug-in

A plug-in is released by the `version` in its `BUILD.bazel`:

```starlark
synth_plugin(
    name = "Moono",
    version = "1.0.0",
    ...
)
```

Once `main` is green, `release-plugins.yml` finds versions with no finished release,
tagged like `moono-v1.0.0`. It signs, notarizes and checks a package for each, then publishes it as
a beta. A plug-in that declares no version is never released,
and its builds say 0.0.1, so no release can.

Each release has a package for Mac and a `.tar.gz` for Linux. A synth's also has its app for each.
An effect's never has one: installers, including those already out, list whatever has an app as an instrument.
Nor has a modulator's, so they list it with the effects, though a host takes it for an instrument.
`try-linux-plugin` expects no sound from one.
It isn't finished without all of them, so one that fails holds back the rest. They share a version,
and a promotion covers them all.

The same pull request points the download link in the plug-in's README at that version, and renames
`Unreleased` in its `CHANGELOG.md` to it. Linux players get it from
[`muchq-plugins`](../../../apps/installer_linux/README.md), which reads GitHub's list of releases.
Players read it under **About**, beside the version, and on the release itself.
`<Name>_about_test` fails without it.

Once a version is on `main`, what its changelog says can't change, even before its release is
finished. `scripts/changelogs-frozen` fails in `test-deploy` if it does. That is usually a merge: Git
puts an item written under `Unreleased` into the version that heading became. Move it to a new
`Unreleased` above that version, or to a higher version if you are releasing one.
If you revert a pull request that raised a version, keep its section, and raise the version again.
To correct a mistake in one, such as a wrong link, an admin has to merge past the failing check. The
release's own notes need `gh release edit` too.

A synth's README names its apps, and it needs a `docs/icon.icns`. `<Name>_app_test` draws it, and says
where to copy it from.

It also needs `docs/poster.jpg` and `docs/poster.json`, which are its About without the words, for
MuchQ Installer to show. `<Name>_poster_test` draws them, and says where to copy them from. Write
`about` in the `.json` yourself, to say what the plug-in is and does, and put the same in `ABOUT` in
`muchq-plugins`.
Later versions need new ones only if the poster changes. Players see them from the next release of
MuchQ Installer, so raise its version too if that matters now.

The package installs the VST3 and the Audio Unit in the player's own
`~/Library/Audio/Plug-Ins`, which needs no password. The Linux file holds the VST3, for
`muchq-plugins` to unpack into `~/.vst3`. The Mac app is a notarized `.zip`, and the Linux one is a
single file to run. Nothing for Linux is signed. MuchQ Installer offers the plug-ins and the apps, and
`muchq-plugins` the plug-ins and MuchQ Studio.

## MuchQ Installer

[MuchQ Installer](../../../apps/installer_mac/README.md) is released the same way, with these
differences:

- Its version is `CFBundleShortVersionString` in its `Info.plist`, and its tags look like
  `installer_mac-v1.0.0`.
- Its download link is in its own README, and players read its changelog only on the release.
  `scripts/test-plugin-release` fails without either.
- From 1.2.0 on it offers its own updates, by the same two channels. Versions already out look for its tag, its
  file names and its bundle ID, so changing one leaves them unable to update.
- Before making 1.3.0 or later stable, also update to it from the version before, in your Applications folder. A
  version that can't update itself can't be mended by an update.
- It is a notarized disk image for players, and a notarized `.zip` that it updates itself from. Neither needs a
  Developer ID Installer certificate.
- To try a beta, download the disk image in a browser, drag the app out, open it, and install a
  plug-in with it.

## MuchQ Studio

[MuchQ Studio](../../../apps/studio/README.md) is released the same way, with these differences:

- Its version is `_VERSION` in its `BUILD.bazel`, and its tags look like `studio-v0.1.0`.
- It is a notarized `.zip` for Mac and a `.tar.gz` for Linux, with no `.pkg`. MuchQ Installer offers it from 1.5.0
  on, and so does `muchq-plugins`.
- Installers already out look for its tag, its files, the app's name and its bundle ID, so changing one leaves them
  unable to update it. Its Linux file holds only `MuchQ-Studio`.
- `muchq-plugins` finds what it installed in `~/.local/share/MuchQ-Studio`, by its `Contents/Resources/muchq-version`,
  with `com.muchq.studio.desktop` among the desktop's apps. Changing one strands what players have.
- `about_test` draws its `docs/poster.*`. Put its `about` in `ABOUT` in `muchq-plugins` too.
- Its [entitlements](../../../apps/studio/entitlements.plist) let it load plug-ins that we didn't sign, and those
  that make code as they run. `plugin-package verify` fails without them.
- On a Mac it has to find a plug-in that we didn't sign, so Moono is installed first, signed by nobody. On Linux it has to find Moono, and play it
  for a key.

## The offline installer

One download with every plug-in, for machines that are never online. It has a `.pkg` for Mac and a `.tar.gz`
for Linux, and is tagged like `offline-v2027.01.15`.

- **It is made by itself.** `release-offline.yml` looks once a day, and makes another if the newest stable
  version of any plug-in isn't what the last one held. To have it sooner, run it by hand:
  `gh workflow run release-offline.yml`. It makes one a day at most. If one fails, do the same rather than re-run it.
- **It is never a beta.** It holds only stable releases, just as they were published. Mac ones have to be
  signed by us and notarized, and Linux ones only match their checksums.
- **It leaves a newer version alone,** and presets too. Moving a machine back to an older version means removing the
  newer one first.
- **Its notes list what it holds,** which is how the next run knows. Editing that list makes another.

## If a release fails

Each plug-in is released on its own, so one can fail while the others go out. One with a Linux file
that is refused stops before signing, and the `build` job says why. Its README's download
link is dead until it succeeds. They are built together, so a build that fails stops them all.

The tag comes last, so a failed release leaves none. Fix the cause, then either:

- **Re-run the failed jobs**, if the cause was outside the code, such as a secret or Apple being down.
  That builds the same commit again. If a later run has released the version since, it
  does nothing and passes.
- **Let the next green `main` try**, if the fix was a commit. A re-run wouldn't have it. If players
  should read about the fix, raise the version and put it under that.

"Couldn't ask GitHub" says nothing about the release itself. Re-run the failed jobs, and delete nothing.

"Tagged, but has no finished release" means someone made the tag by hand, or removed the release
or one of its files. Releasing would publish whatever the tag points at, so every green `main`
fails this way until it is settled. If nobody has downloaded that version, delete any release and
the tag, then re-run:

```sh
gh release delete moono-v1.0.0 --repo muchq/MoonBase   # if there is one
git push origin :refs/tags/moono-v1.0.0
```

If anyone might have it, leave it and release a higher version.

## Beta and stable

Every release starts as a beta, which is a GitHub pre-release. To make it stable:

1. Download the package in a browser, install it, and play a note in a DAW. Do the same on Linux with
   the command in the README and `--beta`. Open a synth's app on both, and play it with a MIDI keyboard.
2. Promote it:

   ```sh
   gh release edit moono-v1.0.0 --repo muchq/MoonBase --prerelease=false
   ```

That changes no files, so what was tried is what everyone gets. If a beta is bad, leave it
and release a higher version.

MuchQ Installer and `muchq-plugins` offer both: stable has the newest promoted version, and beta has the newest of all.
Until Studio has a stable version, both offer its betas.

## Before the first release

- Set up the secrets below.
- Check that JUCE's commercial license still covers us:
  [Moono's README](../../../apps/moono/README.md#licensing) has the terms. **Licenses** in each
  plug-in shows both of JUCE's licenses, with the AGPL in full.

## Secrets

Two are new. They belong to a GitHub environment that only `main` can use, because
whoever holds them can sign software as us.

| Secret | Where | What |
|---|---|---|
| `DEVELOPER_ID_CERTS_P12` | environment `plugin-release` | Both Developer ID certificates and their private keys, base64-encoded |
| `DEVELOPER_ID_CERTS_PASSWORD` | environment `plugin-release` | The password chosen when exporting them |
| `APP_STORE_CONNECT_API_KEY` | repository, already set for iOS | The `.p8` key, base64-encoded |
| `APP_STORE_CONNECT_API_KEY_ID` | repository, already set for iOS | Its Key ID |
| `APP_STORE_CONNECT_ISSUER_ID` | repository, already set for iOS | The team's Issuer ID |

The iOS distribution certificate can't be used here. No provisioning profile, App ID or
app-specific password is needed.

### 1. Make two signing requests

Apple takes each request once, so make one for each certificate.

On your Mac, in **Keychain Access**:

1. Choose **Keychain Access → Certificate Assistant → Request a Certificate From a
   Certificate Authority**.
2. Enter your email address and a name: `MuchQ Developer ID Application` for
   one, `MuchQ Developer ID Installer` for the other. Leave the CA address
   empty.
3. Choose **Saved to disk**, and save the `.certSigningRequest` file under a name that says which.

Each puts a private key in your login keychain. Its certificate only works with that key, so
do the rest on the same Mac.

### 2. Create the two certificates

Only the Account Holder can. Do this twice, each with its own request: once for
**Developer ID Application**, which signs the plug-ins, and once for **Developer ID
Installer**, which signs the package.

1. Open [Certificates](https://developer.apple.com/account/resources/certificates/list)
   and click **+**.
2. Under **Software**, choose the certificate. Apple may list both under **Developer ID**.
3. If asked for an intermediary, choose **G2 Sub-CA**. The previous one
   [expires on February 1, 2027](https://developer.apple.com/help/account/certificates/replace-developer-id-certificates).
4. Upload the request, then download the `.cer` and double-click it.

Check that this lists both, with your team ID in brackets:

```sh
security find-identity -v | grep "Developer ID"
```

If one is missing, install the **Developer ID - G2** intermediate from
[Apple's certificate authority](https://www.apple.com/certificateauthority/).

### 3. Export them

1. In Keychain Access, open the **login** keychain and **My Certificates**.
2. Select one Developer ID Application and one Developer ID Installer certificate with ⌘-click.
   Take the newest of each: signing fails if the file has two of a kind. Each should have a
   private key under it.
3. Choose **File → Export Items**, format **Personal Information Exchange (.p12)**, and save
   as `developer-id.p12` with a strong password.

### 4. Add the environment and its secrets

In the repository's **Settings → Environments**, create `plugin-release`. Under **Deployment
branches and tags**, choose **Selected branches and tags** and add `main`. Do this before the
first release, or GitHub creates the environment with no such limit. Then:

```sh
base64 -i developer-id.p12 | gh secret set DEVELOPER_ID_CERTS_P12 --repo muchq/MoonBase --env plugin-release
gh secret set DEVELOPER_ID_CERTS_PASSWORD --repo muchq/MoonBase --env plugin-release   # asks for it
```

Keep the `.p12` and its password in a password manager, and delete the file.

### 5. Check the notary's key

Notarizing reuses the App Store Connect key that uploads the iOS apps. It has to be a **team**
key, since the workflow sends an Issuer ID. Try it with the `.p8` file:

```sh
xcrun notarytool history --key AuthKey_XXXXXXXXXX.p8 --key-id XXXXXXXXXX --issuer <issuer-id>
```

An empty history is a pass. A complaint about an agreement means the Account Holder has to
accept one at [developer.apple.com/account](https://developer.apple.com/account). If the key is
refused or its file is lost, make another under [Users and Access → Integrations → Team
Keys](https://appstoreconnect.apple.com/access/integrations/api). The role the iOS setup uses is
**App Manager**. Replace all three `APP_STORE_CONNECT_*` secrets together, since the iOS releases
use them too.

### Every year

G2 certificates last one year. Repeat steps 1 to 4 before they expire, and
export only the new pair. Packages already
published keep working, because their signatures are timestamped.

If the key leaks, email product-security@apple.com to [have the certificates
revoked](https://developer.apple.com/support/certificates/).

## What is checked

- A release fails unless `scripts/plugin-package verify` passes: Gatekeeper accepts the package as
  notarized, the package and both bundles are stapled, both signatures are valid, and the only place it can
  install to is the player's own plug-in folder. The package is
  then installed on the runner, and `auval` has to pass. An app has to be notarized,
  stapled and validly signed, and then open. So does MuchQ Installer's disk image, which also has to hold the
  app, lead to Applications and have its layout.
- `scripts/try-linux-plugin` runs each README's command, and so `muchq-plugins`, on a bare Ubuntu 22.04, the oldest distro
  they name. It fails if a plug-in needs a newer glibc or a library its README doesn't list, or if
  one host gets no sound from it or another can't open its window. An app has to open its window and
  make a sound when a key is pressed, with a file for a sound card. Our builds need glibc 2.27, so
  older distros may work, but nothing checks that.
- A pull request that touches packaging or a plug-in's `BUILD.bazel` rehearses all of them on a
  Mac without certificates. It shows that `verify` refuses unsigned and ad-hoc signed builds, then
  installs each one, runs `auval` and opens the apps. A change to MuchQ Installer's version,
  `build-app` or `disk-image` does the same. `scripts/plugin-rehearsal-needed` has the whole list, and the
  `plugin-rehearsal` check passes at once for any other change, and in the merge queue.
- The offline installer's package gets the same checks, for every plug-in in it. Its Linux file is installed on
  Ubuntu 22.04 with no connection, and a host has to get sound out of each. A pull request that touches either
  rehearses both, with the plug-ins that are out, and shows that a newer version stays and an older one is replaced.
- Nothing checks a real sound card or MIDI keyboard. `<Name>_app_test` has stand-ins for both.
- `scripts/test-plugin-release` covers the scripts on Linux, with stand-ins for Apple's tools.

To try a package from your own build:

```sh
bazel build --remote_download_outputs=toplevel //domains/media/apps/moono:Moono_macos
scripts/plugin-package build bazel-bin/domains/media/apps/moono/Moono_macos /tmp/out
scripts/plugin-package try /tmp/out/Moono-*.pkg   # or the app's .zip or .dmg
```

Or on Linux, with Docker:

```sh
bazel build --remote_download_outputs=toplevel //domains/media/apps/moono:Moono_linux   # or Moono_app_linux
scripts/try-linux-plugin bazel-bin/domains/media/apps/moono/Moono-1.1.0-linux-x86_64.tar.gz
```
