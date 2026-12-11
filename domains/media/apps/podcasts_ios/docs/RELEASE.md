# Podcasts iOS — Release

`.github/workflows/release-podcasts-ios.yml` runs after each green `main`
build. If `Info.plist`'s `CFBundleShortVersionString` has no
`podcasts-ios-v<version>` tag yet, it does four things:

1. Tags that version.
2. Builds a signed arm64 IPA. `CFBundleVersion` is set to the run number.
3. Attaches the IPA to a GitHub Release.
4. Uploads the IPA to TestFlight with `fastlane pilot`.

Ship a new version by bumping `CFBundleShortVersionString`. A tag is consumed
even by an unsigned fallback build or a failed upload. If a release fails, fix
it and bump the version, and the fix's merge releases the new one. Re-running
the failed run replays its own copy of the workflow, broken step included. A
deleted tag is only picked up by the next green `main`, from whatever commit
that is.

## One-time setup

The signing certificate and App Store Connect key are shared with wordchains
(see `domains/games/apps/wordchains_ios/docs/RELEASE.md`):

- `IOS_DISTRIBUTION_CERT_P12`
- `IOS_DISTRIBUTION_CERT_PASSWORD`
- `APP_STORE_CONNECT_API_KEY_ID`
- `APP_STORE_CONNECT_ISSUER_ID`
- `APP_STORE_CONNECT_API_KEY`

This app needs these, too:

1. **App ID.** Register `com.muchq.podcasts` under Certificates, Identifiers &
   Profiles. It needs no capabilities, because background audio is an
   `Info.plist` key.
2. **Profile.** Create an App Store distribution profile for that App ID with
   the existing distribution certificate.
3. **Secret.** Set `IOS_PODCASTS_PROVISIONING_PROFILE` to the profile,
   base64-encoded:

   ```sh
   base64 -i Podcasts.mobileprovision | gh secret set IOS_PODCASTS_PROVISIONING_PROFILE
   ```

4. **App record.** Create it in App Store Connect with bundle ID
   `com.muchq.podcasts`, named TippyCasts. The bundle's `CFBundleName` and
   `CFBundleDisplayName` must be a name no other app holds, so they match the
   record; "Podcasts" is Apple's (ITMS-90129).

Without the secret, the workflow builds unsigned and skips the upload. Without
the app record, the upload fails. Either way, the version is tagged and a bump
is needed.

## Checks before release

- `//domains/media/apps/podcasts_ios:app_store_test` runs on Linux. It checks
  the app names, the plist keys, the Icon Composer bundle, iPhone-only targeting, the signing
  wiring and the privacy manifest.
- `test-ios` builds the IPA. It checks that the names, icon, privacy manifest, device
  family and background audio made it into the bundle.

The icon is a placeholder: `Sources/AppIcon.icon`, an Icon Composer bundle (iOS
26 refuses a legacy `.appiconset`). Replace it with one made in Icon Composer,
keeping the name; `app_store_test` checks its shape.
