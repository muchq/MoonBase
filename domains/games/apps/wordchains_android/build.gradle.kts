plugins {
    id("com.android.application") version "9.5.3"
    id("org.jetbrains.kotlin.plugin.compose") version "2.4.21"
}

buildscript {
    dependencies {
        // The Android plugin brings an older Kotlin; the Compose compiler needs its own version.
        classpath("org.jetbrains.kotlin:kotlin-gradle-plugin:2.4.21")
    }
}

val games = rootDir.resolve("../..")

// The word lists the web app ships, which its word_lists_test holds to their sources.
val wordLists = tasks.register<Sync>("wordLists") {
    from(games.resolve("apps/wordchains_site/public/play")) {
        include("words.txt", "common_words.txt", "SCOWL_COPYRIGHT.txt")
    }
    into(layout.buildDirectory.dir("wordLists"))
}

android {
    namespace = "com.muchq.wordchains"
    compileSdk { version = release(37) { minorApiLevel = 1 } }

    defaultConfig {
        // Google Play knows the app by this id for good.
        applicationId = "com.muchq.wordchains"
        // java.time, which the rules use.
        minSdk = 26
        targetSdk = 37
        // Google Play takes a code once; the release workflow gives each build a higher one.
        versionCode = providers.gradleProperty("versionCode").orNull?.toInt() ?: 1
        // A version main hasn't tagged is a release: see docs/RELEASE.md.
        versionName = "1.0.0"
    }

    buildFeatures.buildConfig = true

    // Without a key the bundle is unsigned, and Google Play refuses it.
    val uploadKeystore = providers.environmentVariable("UPLOAD_KEYSTORE_FILE").orNull
    if (uploadKeystore != null) {
        signingConfigs.create("upload") {
            storeFile = file(uploadKeystore)
            storePassword = providers.environmentVariable("UPLOAD_KEYSTORE_PASSWORD").get()
            keyAlias = "upload"
            keyPassword = storePassword
        }
    }

    buildTypes {
        release {
            signingConfig = signingConfigs.findByName("upload")
            isMinifyEnabled = true
            isShrinkResources = true
            proguardFiles(getDefaultProguardFile("proguard-android-optimize.txt"))
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    // The rules, which Bazel tests.
    sourceSets["main"].kotlin.directories += games.resolve("libs/wordchains_kt/src/main/kotlin").path

    lint {
        warningsAsErrors = true
        // A new release of a dependency must not fail an unrelated change.
        disable += setOf("AndroidGradlePluginVersion", "GradleDependency", "NewerVersionAvailable", "OldTargetApi")
    }

    testOptions.unitTests {
        isIncludeAndroidResources = true
        all { it.maxHeapSize = "2g" }
    }
}

androidComponents.onVariants { variant ->
    variant.sources.assets?.addGeneratedSourceDirectory(wordLists) {
        objects.directoryProperty().fileProvider(wordLists.map { task -> task.destinationDir })
    }
}

dependencies {
    val compose = platform("androidx.compose:compose-bom:2026.12.00")
    implementation(compose)
    implementation("androidx.compose.material3:material3")
    implementation("androidx.activity:activity-compose:1.13.1")
    implementation("androidx.datastore:datastore:1.3.0")
    implementation("androidx.lifecycle:lifecycle-runtime-compose:2.11.1")

    debugImplementation("androidx.compose.ui:ui-test-manifest")

    testImplementation(compose)
    testImplementation("androidx.compose.ui:ui-test-junit4")
    testImplementation("org.assertj:assertj-core:3.27.7")
    testImplementation("org.jetbrains.kotlinx:kotlinx-coroutines-test:1.11.0")
    testImplementation("org.robolectric:robolectric:4.18.1")
}
