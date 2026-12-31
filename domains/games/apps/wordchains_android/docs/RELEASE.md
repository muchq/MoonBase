# Releasing Word Chains for Android

To release, raise `versionName` in `build.gradle.kts` and merge. After `main` goes green, `release-wordchains-android.yml`:

1. finds no `wordchains-android-v<version>` tag, runs the tests and lint, and builds the bundle
2. signs it with the upload key in a separate job, and keeps it as the run's `wordchains-android-release` artifact for 90 days
3. uploads it to Google Play's internal track
4. tags the commit

A failed release has no tag, so the next green `main` tries again; you don't need a new version. Don't re-run one that got as far as Google Play: it would send the same version code, which Play refuses. Without the upload key it stops with a warning and tags nothing. Without the Play key it skips step 3, and you upload the artifact by hand.

Promote a release from internal to closed to production in the Play Console.

On every PR that touches the app, `test-android` builds a release bundle, signs it with a throwaway key, and checks its signature, version code and permissions (`test-release-bundle`).

## First release

### 1. Play Console account

- [ ] Pay the one-time $25 at [play.google.com/console](https://play.google.com/console) and verify your identity.
- [ ] Verify an Android phone in the Play Console mobile app. New personal accounts need this before they can publish.
- [ ] Start finding 12 testers: [the closed test](#5-closed-test) takes at least 14 days.
- [ ] Create the app: "Word Chains: Word Ladder", English (US), game, free.

### 2. Upload key

Google holds the key that signs what players install. This one only proves an upload is yours, and Google can reset it if you lose it.

```bash
cd "$(mktemp -d)"   # anywhere outside the repo
keytool -genkeypair -keystore upload.p12 -storetype PKCS12 -alias upload \
  -keyalg RSA -keysize 4096 -validity 10000 -dname "CN=Word Chains"
base64 < upload.p12
```

- [ ] Keep `upload.p12` and its password in your password manager, then delete the file.
- [ ] In the repo's settings, open the `wordchains-android-release` environment, or make it. Limit its deployment branches to `main` before adding a secret: GitHub makes it without a limit when the workflow first runs.
- [ ] Give it these secrets:

| Secret | Value |
|---|---|
| `ANDROID_UPLOAD_KEYSTORE` | what `base64` printed |
| `ANDROID_UPLOAD_KEYSTORE_PASSWORD` | the password you gave `keytool` |

The next green `main` releases 1.0.0. To release now, choose "Re-run all jobs" on the latest successful run of "Release wordchains-android".

### 3. Internal test

- [ ] On the internal track, make a tester list with your own Google account on it.
- [ ] Download `wordchains-android-release` from that run. Upload its `.aab` to the internal track by hand: Google's API can't make an app's first upload.
- [ ] Install it from the internal test link and run through [the checklist](#on-a-phone).

### 4. Store listing and forms

- [ ] Listing: the text, icon and feature graphic are in [`store/`](../store). `StoreListingTest` holds them to Play's limits. Category: Word. Email: `hello@wordchains.uk`.
- [ ] Screenshots: pick two to eight from the run's `wordchains-android-screenshots` artifact.
- [ ] Privacy policy: `https://wordchains.uk/privacy`.
- [ ] Data safety: collects and shares no data. The app has no network permission; `test-release-bundle` fails if it gains one.
- [ ] Ads: none. App access: nothing is restricted.
- [ ] Financial features: none. Health apps: none.
- [ ] Target audience: 13 and over. Including children brings in Play's Families policy.
- [ ] Content rating: answer the questionnaire. There is no violence, chat, purchases or user content.

### 5. Closed test

- [ ] Promote the release to a closed track. A new personal account needs 12 testers opted in for 14 days in a row before Google allows production. Have a few spare.
- [ ] Apply for production access, then promote.

### 6. Automatic uploads

Do this once the app is past Play's "draft" state. Before that Google refuses API releases, and every green `main` would retry and fail.

- [ ] In a Google Cloud project, enable the Google Play Android Developer API. Create a service account and a JSON key for it.
- [ ] In the Play Console, under Users and permissions, invite the service account's email with permission to release this app to testing tracks only.
- [ ] Add the JSON to the environment as `PLAY_SERVICE_ACCOUNT_JSON`, then delete the file.

### 7. After launch

- [ ] Link the listing from wordchains.uk.

## On a phone

No test runs the app on a device, so check each release there:

- [ ] Solve a Quick Play. The keyboard opens by itself, stays up between words, and doesn't cover the chain or the field.
- [ ] Solve the daily, share it, and reopen the app: the result is still there.
- [ ] Play a Time Attack. Leave the app past the deadline and come back to the summary.
- [ ] Feel a tick for an accepted word and a different buzz for a refused one.
- [ ] With TalkBack on, hear each accepted word, each refusal and how the game ended.
- [ ] Look at it in dark mode, at the largest text size, and turned sideways.
- [ ] Update from the previous version: the stats survive.
