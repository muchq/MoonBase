# Word Chains for Android

Quick Play, the Daily Challenge and Time Attack in Jetpack Compose ([#1811](https://github.com/muchq/MoonBase/issues/1811)). It asks for no permissions and never touches the network. It has no races, sounds or word definitions yet, and isn't on Google Play.

It is a Gradle project, not a Bazel one. The rules compile in from [`wordchains_kt`](../../libs/wordchains_kt), where Bazel tests them. The word lists come from [`wordchains_site`](../wordchains_site/public/play), where `word_lists_test` holds them to their sources.

`WordChains` is what the app shows and what a player can do. It belongs to the process, not the activity. `ui/` draws it. `StatsSerializer` defines the saved file: phones hold files in that format, so new code must still read them.

## Build and test

You need JDK 21 and the Android SDK, with `ANDROID_HOME` set or `sdk.dir` in `local.properties`. Gradle fetches the SDK packages it lacks once their licenses are accepted.

```bash
./gradlew testDebugUnitTest lintDebug bundleRelease   # what CI's test-android job runs
./gradlew installDebug                                # onto a connected phone
```

The tests run on the JVM with Robolectric. `ScreenshotTest` draws every screen to `build/screenshots`, in light, dark, large text and tablet; CI uploads them with the unsigned bundle. No test covers a real keyboard, haptics, TalkBack or the R8 build, so try those on a phone.
