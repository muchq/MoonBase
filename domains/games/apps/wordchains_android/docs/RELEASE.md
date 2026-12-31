# Releasing Word Chains for Android

To release, raise `versionName` in `build.gradle.kts` and merge. After `main` goes green, `release-wordchains-android.yml`:

1. finds no `wordchains-android-v<version>` tag, and runs the tests and lint
2. builds the bundle, signs it with the upload key, and keeps it as the run's `wordchains-android-release` artifact for 90 days
3. uploads it to Google Play's internal track
4. tags the commit

A failed release has no tag, so the next green `main` tries again; you don't need a new version. Without the upload key it stops with a warning and tags nothing. Without the Play key it skips step 3, and you upload the artifact by hand.

Promote a release from internal to closed to production in the Play Console.

On every PR that touches the app, `test-android` builds a release bundle with a throwaway key and checks its signature, version code and permissions (`test-release-bundle`).

## First release

### 1. Play Console account

- [ ] Pay the one-time $25 at [play.google.com/console](https://play.google.com/console) and verify your identity.
- [ ] Create the app: "Word Chains: Word Ladder", English (US), game, free.

### 2. Upload key

Google holds the key that signs what players install. This one only proves an upload is yours, and Google can reset it if you lose it.

```bash
keytool -genkeypair -keystore upload.p12 -storetype PKCS12 -alias upload \
  -keyalg RSA -keysize 4096 -validity 10000 -dname "CN=Word Chains"
base64 < upload.p12 | tr -d '\n'
```

- [ ] Keep `upload.p12` and its password in your password manager, never in the repo.
- [ ] In the repo's settings, make an environment named `wordchains-android-release` that only `main` can deploy to.
- [ ] Give it these secrets:

| Secret | Value |
|---|---|
| `ANDROID_UPLOAD_KEYSTORE` | what `base64` printed |
| `ANDROID_UPLOAD_KEYSTORE_PASSWORD` | the password you gave `keytool` |

The next green `main` releases 1.0.0.

### 3. Internal test

- [ ] Download `wordchains-android-release` from that run. Upload its `.aab` to the internal track by hand: Google's API can't make an app's first upload.
- [ ] Install it from the internal test link and run through [the checklist](#on-a-phone).

### 4. Store listing and forms

- [ ] Listing: the text, icon and feature graphic are in [`store/`](../store). `StoreListingTest` holds them to Play's limits. Category: Word. Email: `hello@wordchains.uk`.
- [ ] Screenshots: pick two to eight from `phone/` in the release artifact.
- [ ] Privacy policy: `https://wordchains.uk/privacy`.
- [ ] Data safety: collects and shares no data. The app has no network permission; `test-release-bundle` fails if it gains one.
- [ ] Ads: none. App access: nothing is restricted.
- [ ] Target audience: 13 and over. Including children brings in Play's Families policy.
- [ ] Content rating: answer the questionnaire. There is no violence, chat, purchases or user content.

### 5. Closed test

- [ ] Promote the release to a closed track. A new personal account needs 12 testers opted in for 14 days in a row before Google allows production. Recruit a few spare.
- [ ] Apply for production access, then promote.

### 6. Automatic uploads

Do this once the app is past Play's "draft" state. Before that Google refuses API releases, and every green `main` would retry and fail.

- [ ] In a Google Cloud project, enable the Google Play Android Developer API. Create a service account and a JSON key for it.
- [ ] In the Play Console, under Users and permissions, invite the service account's email with permission to release this app to testing tracks only.
- [ ] Add the JSON to the environment as `PLAY_SERVICE_ACCOUNT_JSON`.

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
