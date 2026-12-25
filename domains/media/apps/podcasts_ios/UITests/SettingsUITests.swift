import XCTest

/// The library's title, and About and Settings from its menu. That settings
/// persist across launches is in PodcastKitTests; the demo library is new
/// on every launch.
final class SettingsUITests: XCTestCase {
    override func setUpWithError() throws {
        continueAfterFailure = false
    }

    /// One launch: the library's title, then its menu, then About from it.
    func testTheLibraryTitleMenuAndAbout() throws {
        let app = launch()
        let title = libraryTitle(app)
        XCTAssertTrue(title.appears(timeout: 10))
        XCTAssertEqual(title.label, "TippyCasts")
        // No system title beside ours; the tab bar's Podcasts doesn't count.
        XCTAssertFalse(app.navigationBars.staticTexts["Podcasts"].exists)
        capture("18-library-title")
        // Once, at the leading edge, level with the menu.
        let width = app.windows.firstMatch.frame.width
        let named = app.descendants(matching: .any).matching(NSPredicate(format: "label == 'TippyCasts'"))
        XCTAssertLessThan(title.frame.minX, width / 4, "title at \(title.frame)")
        let menu = app.buttons["library-menu"].frame
        XCTAssertEqual(title.frame.midY, menu.midY, accuracy: 8, "title at \(title.frame), menu at \(menu)")
        let around = title.frame.insetBy(dx: -4, dy: -4)
        for i in 0..<named.count {
            let frame = named.element(boundBy: i).frame
            XCTAssertTrue(around.contains(frame), "a second TippyCasts at \(frame), title at \(title.frame)")
        }

        // The menu offers Settings, not Import.
        app.buttons["library-menu"].tap()
        XCTAssertTrue(app.buttons["Settings"].appears(timeout: 5))
        XCTAssertFalse(app.buttons["Import OPML"].exists)

        // About shows the version, and a version bump adds its line to Changelog.
        app.buttons["About"].tap()
        let version = app.staticTexts["about-version"]
        XCTAssertTrue(version.appears(timeout: 5))
        XCTAssertNotNil(version.label.wholeMatch(of: /Version \d+(\.\d+)+ \(\d+\)/), version.label)
        XCTAssertTrue(app.staticTexts["TippyCasts"].exists)
        let installed = try XCTUnwrap(version.label.firstMatch(of: #/Version (\S+) /#)).1
        XCTAssertTrue(app.staticTexts[String(installed)].exists, "no changelog entry for \(installed)")
        capture("16-about")
    }

    /// The refresh at every launch leaves the bar's shape alone. It passed with the spinner
    /// beside the title too: it pins the shape, not the device-only fold.
    func testTheTitleAndMenuStayWhileRefreshingAndAfter() {
        let app = launch(["-demoRefresh"])
        let title = libraryTitle(app)
        XCTAssertTrue(title.appears(timeout: 10))
        let refreshing = app.descendants(matching: .any)["library-refreshing"]
        XCTAssertTrue(refreshing.appears(timeout: 5), "the launch refresh")
        capture("31-refreshing")
        XCTAssertTrue(title.isHittable, "title folded away while refreshing")
        XCTAssertTrue(app.buttons["library-menu"].isHittable, "menu folded away while refreshing")
        // A menu opened mid-refresh still works once the refresh ends under it.
        app.buttons["library-menu"].tap()
        XCTAssertTrue(app.buttons["Settings"].appears(timeout: 5))
        XCTAssertTrue(refreshing.disappears(timeout: 15), "the refresh never ended")
        XCTAssertTrue(app.buttons["Settings"].isHittable, "the menu broke when the refresh ended")
        app.buttons["Settings"].tap()
        XCTAssertTrue(app.buttons["settings-playback"].appears(timeout: 5), "Settings didn't open")
    }

    /// The refresh at every launch can end with the menu open; the menu still works.

    /// One title, large and leading, level with the menu: no system title, large or inline, beside it.



    func testRelaunchRestoresMusicPaused() {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo", "-noAnimations"]
        app.launchEnvironment["DEMO_LIBRARY_ID"] = UUID().uuidString
        app.launch()
        openMenu(app, "Settings")
        openTabBar(app)
        let toggle = app.switches["settings-tab-music"]
        if !toggle.isHittable { app.swipeUp() }
        flipTab(toggle)
        app.swipeUp()
        let count = app.descendants(matching: .any).matching(identifier: "settings-music-count").firstMatch
        XCTAssertTrue(count.appears(timeout: 10))
        XCTAssertEqual(count.label, "6 songs available")
        capture("51-enabled-music")
        app.closeSettings()
        let music = app.tabBars.buttons["Music"]
        XCTAssertTrue(music.appears(timeout: 5))
        music.tap()
        let songs = app.buttons["Songs"].firstMatch
        XCTAssertTrue(songs.appears(timeout: 10))
        songs.tap()
        let song = app.buttons["song-2"]
        XCTAssertTrue(song.appears(timeout: 10))
        song.tap()
        XCTAssertTrue(app.buttons["Pause Music"].appears(timeout: 5))
        let bar = app.buttons["music-player"]
        bar.tap()
        let pause = app.buttons["music-detail-toggle"]
        XCTAssertTrue(pause.appears(timeout: 5))
        pause.tap()
        XCTAssertTrue(pause.wait(for: \.label, toEqual: "Play Music", timeout: 5))
        let slider = app.sliders["Song Position"]
        XCTAssertTrue(slider.appears(timeout: 5))
        slider.adjust(toNormalizedSliderPosition: 0.5)
        XCTAssertTrue(waitUntil { slider.normalizedSliderPosition > 0.35 })
        let saved = slider.normalizedSliderPosition
        app.terminate()
        app.launch()
        XCTAssertTrue(bar.appears(timeout: 12))
        XCTAssertTrue(music.isSelected)
        XCTAssertTrue(song.appears(timeout: 5))
        XCTAssertTrue(app.buttons["Play Music"].exists)
        capture("49-restored-music")
        bar.tap()
        XCTAssertTrue(app.staticTexts["playing-song"].wait(for: \.label, toEqual: "Golden Hour", timeout: 5))
        XCTAssertTrue(slider.appears(timeout: 5))
        XCTAssertTrue(waitUntil { abs(slider.normalizedSliderPosition - saved) < 0.05 })
        capture("50-restored-position")
    }

    func testMusicSortKeepsPlayingOrder() {
        let app = launch()
        openMenu(app, "Music")
        let songs = app.buttons["Songs"].firstMatch
        XCTAssertTrue(songs.appears(timeout: 15))
        songs.tap()
        let afterglow = app.buttons["song-1"]
        let golden = app.buttons["song-2"]
        XCTAssertTrue(afterglow.appears(timeout: 5))
        XCTAssertLessThan(afterglow.frame.minY, golden.frame.minY)
        // Sorting sits in the menu, under Settings and About; picking a sort closes it.
        let sort = app.buttons["music-sort"].firstMatch
        let openSort = {
            app.buttons["music-menu"].tap()
            XCTAssertTrue(app.buttons["About"].appears(timeout: 5))
            XCTAssertTrue(sort.appears(timeout: 5))
            sort.tap()
        }
        openSort()
        let recent = app.buttons["Recently Added"].firstMatch
        XCTAssertTrue(recent.appears(timeout: 5))
        capture("55-sort-music")
        recent.tap()
        XCTAssertTrue(waitUntil { golden.exists && afterglow.exists && golden.frame.minY < afterglow.frame.minY })
        capture("56-recent-songs")
        golden.tap()
        XCTAssertTrue(app.buttons["music-player"].appears(timeout: 8))
        openSort()
        let oldest = app.buttons["Oldest First"].firstMatch
        XCTAssertTrue(oldest.appears(timeout: 5))
        capture("57-sort-direction")
        oldest.tap()
        let blue = app.buttons["song-6"]
        XCTAssertTrue(waitUntil { blue.exists && afterglow.exists && blue.frame.minY < afterglow.frame.minY })
        capture("58-oldest-first")

        // Name keeps its own A to Z setting. Playback follows the original newest-first queue.
        openSort()
        XCTAssertTrue(app.buttons["Name"].appears(timeout: 5))
        app.buttons["Name"].tap()
        XCTAssertTrue(waitUntil { afterglow.exists && golden.exists && afterglow.frame.minY < golden.frame.minY })
        app.buttons["music-player"].tap()
        let next = app.buttons["music-detail-next"]
        XCTAssertTrue(next.appears(timeout: 5))
        next.tap()
        XCTAssertTrue(app.staticTexts["playing-song"].wait(for: \.label, toEqual: "Afterglow", timeout: 5))
    }

    func testQueueAlbumNext() {
        let app = launch()
        chooseBackground(app, "Photo")
        openMenu(app, "Music")
        let album = app.buttons["music-group-1"].firstMatch
        XCTAssertTrue(album.appears(timeout: 15))
        album.tap()
        let second = app.buttons["song-2"]
        XCTAssertTrue(second.appears(timeout: 5))
        capture("90-album-photo")
        second.tap()
        let options = app.buttons["music-collection-menu"]
        XCTAssertTrue(options.appears(timeout: 8))
        XCTAssertFalse(app.buttons["music-queue-options"].exists, "a second menu on the album")
        options.tap()
        XCTAssertTrue(app.buttons["Play Next"].appears(timeout: 5))
        XCTAssertTrue(app.buttons["Settings"].exists, "the album's menu is the app menu")
        app.buttons["Play Next"].tap()
        app.buttons["music-player"].tap()
        let title = app.staticTexts["playing-song"]
        XCTAssertTrue(title.wait(for: \.label, toEqual: "Golden Hour", timeout: 5))
        app.buttons["music-detail-next"].tap()
        XCTAssertTrue(title.wait(for: \.label, toEqual: "Afterglow", timeout: 5))
        app.buttons["music-detail-toggle"].tap()
        // No menu on Now Playing: Clear Up Next is a plain button by the queue.
        let playingOptions = app.buttons["playing-clear"].firstMatch
        XCTAssertTrue(playingOptions.appears(timeout: 5))
        XCTAssertEqual(playingOptions.label, "Clear Up Next")
        XCTAssertFalse(app.buttons["Queue Options"].exists, "a menu on Now Playing")
        capture("80-now-playing-clear")
        playingOptions.tap()
        XCTAssertTrue(app.buttons["Clear All"].appears(timeout: 5), "Now Playing's Clear didn't ask")
        app.buttons["Cancel"].tap()
        XCTAssertTrue(playingOptions.appears(timeout: 5), "cancelling kept the queue")
        let repeatMode = app.buttons["Repeat"]
        repeatMode.tap()
        XCTAssertTrue(waitUntil { repeatMode.value as? String == "all" })
        XCTAssertFalse(app.navigationBars.buttons["Done"].exists, "Now Playing still has Done")
        XCTAssertTrue(app.buttons["Stop Music"].exists, "Stop Music stays")
        app.closeSheet("music-close")
        XCTAssertTrue(options.appears(timeout: 5))
        options.tap()
        let clear = app.buttons["Clear Up Next"]
        XCTAssertTrue(clear.appears(timeout: 5))
        clear.tap()
        let confirm = app.buttons["Clear All"]
        XCTAssertTrue(confirm.appears(timeout: 5))
        confirm.tap()
        app.buttons["music-player"].tap()
        XCTAssertTrue(title.wait(for: \.label, toEqual: "Afterglow", timeout: 5))
        XCTAssertTrue(app.staticTexts["End of Queue"].appears(timeout: 5))
        XCTAssertFalse(playingOptions.exists)
        XCTAssertEqual(repeatMode.value as? String, "all")
        app.buttons["Restart Song"].tap()
        app.buttons["Previous Song"].tap()
        XCTAssertTrue(title.wait(for: \.label, toEqual: "Golden Hour", timeout: 5))
    }

    func testLocalMusicPlayback() throws {
        let app = launch()
        openMenu(app, "Music")
        let first = app.buttons["song-1"]
        let album = app.buttons["music-group-1"].firstMatch
        XCTAssertTrue(album.appears(timeout: 15))
        capture("44-music")
        album.tap()
        XCTAssertTrue(first.appears(timeout: 5))
        let play = app.buttons["music-play-all"], shuffle = app.buttons["music-shuffle"]
        XCTAssertTrue(play.isHittable, "no way to play the album without scrolling")
        XCTAssertEqual(play.label, "Play")
        XCTAssertTrue(shuffle.isHittable)
        XCTAssertLessThan(play.frame.maxX, shuffle.frame.minX, "Play comes first")
        try assertDarkText(app.staticTexts["music-song-count"])
        capture("45-album")
        play.tap()
        let bar = app.buttons["music-player"]
        XCTAssertTrue(bar.appears(timeout: 8))
        bar.tap()
        let toggle = app.buttons["music-detail-toggle"]
        XCTAssertTrue(toggle.appears(timeout: 5))
        capture("46-music-player")
        XCTAssertTrue(toggle.isHittable)
        let title = app.staticTexts["playing-song"]
        XCTAssertTrue(title.wait(for: \.label, toEqual: "Afterglow", timeout: 5), "Play starts at the first song")
        XCTAssertEqual(toggle.label, "Pause Music")
        toggle.tap()
        XCTAssertTrue(toggle.wait(for: \.label, toEqual: "Play Music", timeout: 5))
        app.buttons["music-detail-next"].tap()
        XCTAssertTrue(title.wait(for: \.label, toEqual: "Golden Hour", timeout: 5), "then goes on in order")
        app.buttons["Stop Music"].tap()
        XCTAssertTrue(bar.disappears(timeout: 5))
    }

    /// The demo imports a backup of itself as seeded, when the speed was 1×.
    func testRestoringABackupAsksAboutSettings() {
        let app = launch()
        openMenu(app, "Settings")
        openSetting(app, "settings-playback")
        app.buttons["settings-speed"].tap()
        app.buttons["1.5×"].tap()
        back(app)
        openSetting(app, "settings-library")
        XCTAssertTrue(app.buttons["Back Up"].appears(timeout: 5))
        capture("92-library-settings")
        let importing = app.buttons["Import OPML"], close = app.buttons["settings-close"]
        let ask = app.alerts["Replace your settings?"]
        importing.tap()
        XCTAssertTrue(ask.appears(timeout: 5))
        capture("93-restore")
        ask.buttons["Cancel"].tap()
        XCTAssertTrue(ask.disappears(timeout: 5))
        XCTAssertTrue(importing.exists, "Cancel imports nothing and stays here")
        let playback = app.buttons["settings-playback"]
        for (answer, speed) in [("Keep My Settings", "1.5×"), ("Replace Settings", "1×")] {
            importing.tap()
            XCTAssertTrue(ask.appears(timeout: 5))
            ask.buttons[answer].tap()
            XCTAssertTrue(importing.disappears(timeout: 5), "Settings didn't close")
            XCTAssertFalse(close.exists)
            openMenu(app, "Settings")
            XCTAssertTrue(playback.appears(timeout: 5))
            XCTAssertTrue(playback.label.hasSuffix(" \(speed)") || playback.label.hasSuffix(", \(speed)"), playback.label)
            openSetting(app, "settings-library")
        }
    }

    func testSettingsKeepWhatYouChoose() {
        let app = launch()
        openMenu(app, "Settings")
        // A short page of links, every one on screen without scrolling.
        let links = ["settings-playback", "settings-appearance", "settings-downloads", "settings-library",
                     "settings-tab-bar", "settings-steps"]
        XCTAssertTrue(app.buttons[links[0]].appears(timeout: 5))
        for link in links { XCTAssertTrue(app.buttons[link].isHittable, link) }
        // Back sits top left on every screen; nothing else is in the bar.
        let bar = app.navigationBars["Settings"]
        let close = bar.buttons["settings-close"]
        XCTAssertLessThan(close.frame.midX, bar.frame.midX, "on the left")
        XCTAssertFalse(bar.buttons["Done"].exists)
        XCTAssertFalse(bar.buttons["About"].exists, "About is in the menu")
        let onlyBack = { (screen: String) in
            let nav = app.navigationBars.firstMatch
            XCTAssertLessThan(nav.buttons.element(boundBy: 0).frame.midX, nav.frame.midX, screen)
            XCTAssertFalse(nav.buttons["Done"].exists, screen)
        }
        openSetting(app, "settings-playback")
        app.buttons["settings-speed"].tap()
        app.buttons["1.5×"].tap()
        onlyBack("playback")
        back(app)
        openSetting(app, "settings-downloads")
        let deletes = app.switches["Delete downloads once played"]
        let autoDownloads = app.switches["Auto-download new podcasts"]
        XCTAssertTrue(deletes.appears(timeout: 5))
        XCTAssertEqual(deletes.value as? String, "0")
        XCTAssertEqual(autoDownloads.value as? String, "0")
        flip(deletes)
        flip(autoDownloads)
        onlyBack("downloads")
        back(app)
        openSetting(app, "settings-library")
        XCTAssertTrue(app.buttons["Import OPML"].appears(timeout: 5))
        XCTAssertTrue(app.buttons["Export OPML"].appears(timeout: 5))
        onlyBack("library")
        back(app)
        let playback = app.buttons["settings-playback"]
        XCTAssertTrue(waitUntil { playback.label.contains("1.5×") }, playback.label)
        XCTAssertTrue(app.buttons["settings-downloads"].label.contains("Auto"), app.buttons["settings-downloads"].label)
        capture("17-settings")
        app.closeSettings()

        openMenu(app, "Settings")
        openSetting(app, "settings-playback")
        let speed = app.buttons["settings-speed"]
        XCTAssertTrue(speed.appears(timeout: 5))
        let shown = "\(speed.label) \(speed.value as? String ?? "")"
        XCTAssertTrue(shown.contains("1.5×"), shown)
        back(app)
        openSetting(app, "settings-downloads")
        XCTAssertTrue(deletes.appears(timeout: 5))
        XCTAssertEqual(deletes.value as? String, "1")
        XCTAssertEqual(autoDownloads.value as? String, "1")
    }

    /// Each choice reaches the library, animating once Settings closes; the
    /// demo has a photo already chosen. The screenshots show what's drawn.
    func testEachBackgroundChoiceReachesTheLibrary() {
        let app = launch()
        let background = app.descendants(matching: .any)["library-background"]
        XCTAssertTrue(background.appears(timeout: 10))
        XCTAssertEqual(background.value as? String, "none")
        chooseAppearance(app, "Dark")
        for (name, kind, shot) in [("Photo", "photo", "19-background-photo"), ("Fractals", "fractal", "20-background-fractal"),
                                   ("Landscape", "landscape", "21-background-landscape"),
                                   ("Deep Space", "space", "22-background-space")] {
            chooseBackground(app, name)
            // Settings' sheet held it still until gone.
            wait(for: [expectation(for: NSPredicate(format: "value == %@", kind), evaluatedWith: background)], timeout: 5)
            capture(shot)
        }
        chooseBackground(app, "None")
        XCTAssertEqual(background.value as? String, "none")
    }

    func testAppearanceChangesWithoutChangingTheBackground() throws {
        let app = launch()
        chooseBackground(app, "Landscape")
        chooseAppearance(app, "Dark")
        capture("84-dark-landscape")
        try assertVisiblePastel(maximumChannel: 130)
        chooseAppearance(app, "Light", screenshot: "83-appearance-setting")
        capture("81-light-landscape")
        try assertVisiblePastel(minimumChannel: 115)
        let background = app.descendants(matching: .any)["library-background"]
        XCTAssertEqual(background.value as? String, "landscape")
        app.tabBars.buttons["Sound"].tap()
        capture("82-light-landscape-sound")
        app.tabBars.buttons["Podcasts"].tap()
        for (name, shot) in [("Photo", "85-light-photo"), ("Fractals", "86-light-fractals"), ("Deep Space", "87-light-space")] {
            chooseBackground(app, name)
            capture(shot)
        }
        chooseAppearance(app, "System")
        chooseBackground(app, "None")
        XCTAssertEqual(background.value as? String, "none")
    }

    /// Every tab and an opened folder sit on the background, and only the
    /// screen showing animates it.
    func testTheBackgroundIsBehindEveryTabAndFolder() {
        let app = launch()
        chooseBackground(app, "Landscape")
        let backgrounds = app.descendants(matching: .any).matching(identifier: "library-background")
        let moving = NSPredicate(format: "value == %@", "landscape")
        for tab in ["Up Next", "Downloads", "Sound", "Podcasts"] {
            app.tabBars.buttons[tab].tap()
            wait(for: [expectation(for: NSPredicate(format: "count == 1"), evaluatedWith: backgrounds.matching(moving))],
                 timeout: 5)
            let values = backgrounds.allElementsBoundByIndex.map { $0.value as? String ?? "" }
            XCTAssertEqual(values.filter { $0 == "landscape" }.count, 1, "\(tab): \(values)")
            XCTAssertTrue(values.allSatisfy { $0.hasPrefix("landscape") }, "\(tab): \(values)")
            if tab == "Sound" { capture("38-sound-background") }
        }
        let news = app.descendants(matching: .any).matching(NSPredicate(format: "label == %@ OR label BEGINSWITH %@", "News", "News,")).firstMatch
        XCTAssertTrue(news.appears(timeout: 5))
        news.tap()
        XCTAssertTrue(app.navigationBars["News"].appears(timeout: 5))
        wait(for: [expectation(for: NSPredicate(format: "count == 1"), evaluatedWith: backgrounds.matching(moving))], timeout: 5)
        XCTAssertEqual(backgrounds.matching(moving).count, 1, "the folder's own, the library's held still")
        capture("39-folder-background")
    }

    func testDeepSpaceInASparseFolder() throws {
        let app = launch()
        chooseBackground(app, "Deep Space")
        for mode in ["Dark", "Light"] {
            chooseAppearance(app, mode)
            let comedy = app.descendants(matching: .any)
                .matching(NSPredicate(format: "label == %@ OR label BEGINSWITH %@", "Comedy", "Comedy,")).firstMatch
            XCTAssertTrue(comedy.appears(timeout: 5))
            comedy.tap()
            let bar = app.navigationBars["Comedy"]
            XCTAssertTrue(bar.appears(timeout: 5))
            capture(mode == "Dark" ? "88-space-dark-folder" : "89-space-light-folder")
            try assertVisiblePlanet()
            if mode == "Dark" {
                try assertVisiblePastel(maximumChannel: 130)
            } else {
                try assertVisiblePastel(minimumChannel: 115)
            }
            bar.buttons.element(boundBy: 0).tap()
        }
    }

    func testReduceMotionHoldsAnimationsStill() {
        let app = launch(["-reduceMotion"])
        chooseBackground(app, "Deep Space")
        XCTAssertEqual(app.descendants(matching: .any)["library-background"].value as? String, "space, still")
        chooseBackground(app, "Landscape")
        XCTAssertEqual(app.descendants(matching: .any)["library-background"].value as? String, "landscape, still")
    }

    /// Dim and blur hold the photo back; a drag and a pinch frame it, and the framing is kept.
    func testThePhotoCanBeFramedDimmedAndBlurred() {
        let app = launch()
        chooseBackground(app, "Photo")
        openMenu(app, "Settings")
        openSetting(app, "settings-appearance")
        let dim = app.sliders["settings-dim"]
        XCTAssertTrue(dim.appears(timeout: 5))
        dim.adjust(toNormalizedSliderPosition: 1)
        app.sliders["settings-blur"].adjust(toNormalizedSliderPosition: 0.25)
        // A slider drag lands near, not on, the position asked for: keep what it read.
        let dimmed = dim.value as? String
        let blurred = app.sliders["settings-blur"].value as? String
        XCTAssertNotEqual(dimmed, "55%", "dim moved")
        XCTAssertNotEqual(blurred, "0 points", "blur moved")
        capture("23-background-controls")
        app.buttons["Position Photo"].tap()
        let framer = app.descendants(matching: .any)["photo-framer"]
        XCTAssertTrue(framer.appears(timeout: 5))
        XCTAssertEqual(framer.value as? String, "zoom 1.0, x 0.00, y 0.00")
        framer.pinch(withScale: 2.5, velocity: 2)
        framer.swipeLeft()
        let framed = framer.value as? String ?? ""
        XCTAssertFalse(framed.hasPrefix("zoom 1.0"), "pinched: \(framed)")
        XCTAssertFalse(framed.contains("x 0.00"), "dragged: \(framed)")
        capture("24-photo-framing")
        app.buttons["framer-done"].tap()
        app.closeSettings()
        capture("25-photo-framed")
        openMenu(app, "Settings")
        openSetting(app, "settings-appearance")
        XCTAssertTrue(dim.appears(timeout: 5))
        XCTAssertEqual(dim.value as? String, dimmed, "dim kept")
        XCTAssertEqual(app.sliders["settings-blur"].value as? String, blurred, "blur kept")
        app.buttons["Position Photo"].tap()
        XCTAssertTrue(framer.appears(timeout: 5))
        XCTAssertEqual(framer.value as? String, framed, "kept")
    }

    private func chooseAppearance(_ app: XCUIApplication, _ name: String, screenshot: String? = nil) {
        openMenu(app, "Settings")
        openSetting(app, "settings-appearance")
        let button = app.segmentedControls.buttons[name]
        XCTAssertTrue(button.appears(timeout: 5))
        button.tap()
        XCTAssertTrue(button.isSelected)
        if let screenshot { capture(screenshot) }
        app.closeSettings()
    }

    private func chooseBackground(_ app: XCUIApplication, _ name: String) {
        openMenu(app, "Settings")
        openSetting(app, "settings-appearance")
        let picker = app.buttons["settings-background"]
        XCTAssertTrue(picker.appears(timeout: 5))
        picker.tap()
        XCTAssertTrue(app.buttons[name].appears(timeout: 5))
        app.buttons[name].tap()
        app.closeSettings()
    }

    func testPinPlaylistsFromThePodcastsMenu() {
        let app = launch()
        let bar = app.tabBars.firstMatch
        XCTAssertTrue(bar.appears(timeout: 10))
        XCTAssertFalse(bar.buttons["Playlists"].exists)
        bar.buttons["Sound"].tap()
        let pink = app.sliders["sound-level-pink"]
        XCTAssertTrue(pink.appears(timeout: 5))
        pink.adjust(toNormalizedSliderPosition: 0.6)
        let last = app.buttons["sound-last"]
        if !last.isHittable { app.swipeUp() }
        last.tap()

        bar.buttons["Podcasts"].tap()
        openMenu(app, "Playlists")
        let save = app.buttons["save-up-next"]
        XCTAssertTrue(save.appears(timeout: 5))
        save.tap()
        let field = app.textFields["playlist-name"]
        XCTAssertTrue(field.appears(timeout: 5))
        field.tap()
        field.typeText("Wind Down")
        app.buttons["playlist-save"].tap()
        let play = app.buttons["Play Wind Down"]
        XCTAssertTrue(play.appears(timeout: 5))
        app.navigationBars.buttons.element(boundBy: 0).tap()

        openMenu(app, "Settings")
        openTabBar(app)
        let toggle = app.switches["settings-tab-playlists"]
        if !toggle.isHittable { app.swipeUp() }
        flipTab(toggle)
        capture("65-pin-playlists")
        app.closeSettings()
        let tab = bar.buttons["Playlists"]
        XCTAssertTrue(tab.appears(timeout: 5))
        tab.tap()
        XCTAssertTrue(play.appears(timeout: 5))
        capture("66-playlists-tab")
        play.tap()
        XCTAssertTrue(app.buttons["queued-sound-toggle"].appears(timeout: 5))
        XCTAssertTrue(tab.isSelected)
    }

    /// The tab bar holds what Settings picks. With only Podcasts, it goes away
    /// and the menu offers the rest.
    func testSettingsPicksTheTabs() {
        let app = launch()
        let bar = app.tabBars.firstMatch
        XCTAssertTrue(bar.appears(timeout: 10))
        XCTAssertEqual(bar.buttons.allElementsBoundByIndex.map(\.label), ["Podcasts", "Up Next", "Downloads", "Sound"])
        bar.buttons["Up Next"].tap()
        XCTAssertTrue(app.staticTexts["Nothing Up Next"].appears(timeout: 5))
        capture("34-tab-bar")
        bar.buttons["Podcasts"].tap()

        // The menu leaves out what has a tab; the tab bar's own Downloads is the one left.
        let downloads = app.buttons.matching(NSPredicate(format: "label == %@", "Downloads"))
        app.buttons["library-menu"].tap()
        XCTAssertTrue(app.buttons["Settings"].appears(timeout: 5))
        XCTAssertEqual(downloads.count, 1, "Downloads is in the menu and the bar")
        XCTAssertTrue(app.buttons["Search Transcripts"].exists, "no tab, so it's in the menu")
        app.buttons["Settings"].tap()
        openTabBar(app)
        let toggle = { (tab: String) in app.switches["settings-tab-\(tab)"] }
        capture("35-tab-settings")
        flipTab(toggle("up_next"))
        flipTab(toggle("transcripts"))
        app.closeSettings()
        XCTAssertTrue(bar.buttons["Transcripts"].appears(timeout: 5))
        XCTAssertEqual(bar.buttons.allElementsBoundByIndex.map(\.label), ["Podcasts", "Downloads", "Transcripts", "Sound"])
        app.buttons["library-menu"].tap()
        XCTAssertTrue(app.buttons["Settings"].appears(timeout: 5))
        XCTAssertEqual(downloads.count, 1)
        XCTAssertFalse(app.buttons["Search Transcripts"].exists, "Transcripts has a tab now")
        app.buttons["Settings"].tap()
        openTabBar(app)
        flipTab(toggle("downloads"))
        flipTab(toggle("transcripts"))
        flipTab(toggle("sound"))
        app.closeSettings()
        XCTAssertTrue(bar.disappears(timeout: 5), "a bar with only Podcasts")
        app.buttons["library-menu"].tap()
        XCTAssertTrue(app.buttons["Downloads"].appears(timeout: 5))
        XCTAssertTrue(app.buttons["Search Transcripts"].exists)
        XCTAssertTrue(app.buttons["Steps"].exists)
        XCTAssertTrue(app.buttons["Up Next"].exists)
        XCTAssertTrue(app.buttons["Music"].exists)
        XCTAssertTrue(app.buttons["About"].isHittable)
        capture("47-library-menu")
        app.buttons["About"].tap()
        XCTAssertTrue(app.staticTexts["about-version"].appears(timeout: 5))
        app.buttons["about-close"].tap()
        openMenu(app, "Sound")
        XCTAssertTrue(app.buttons["sound-play"].appears(timeout: 5))
    }

    /// A row's handle drags its tab along the bar, and each moved tab opens its
    /// own screen. Reorder only: switching a tab on or off would rebuild the bar anyway.
    /// The switches on this screen are `testSettingsPicksTheTabs`'.
    /// One launch: tabs reorder by their handles, then Steps joins the bar and shows the week.
    func testTabsReorderAndTheStepsTabShowsTheWeek() {
        let app = launch()
        openMenu(app, "Settings")
        openTabBar(app)
        let sound = app.switches["settings-tab-sound"], upNext = app.switches["settings-tab-up_next"]
        XCTAssertLessThan(upNext.frame.minY, sound.frame.minY, "the bar's order")
        let handle = app.buttons.matching(NSPredicate(format: "label BEGINSWITH 'Reorder' AND label CONTAINS 'Sound'")).firstMatch
        XCTAssertTrue(handle.appears(timeout: 5), "a handle per row")
        // A handle can exist before it has a frame; dragging from an infinite point throws.
        XCTAssertTrue(waitUntil { handle.frame.midX.isFinite && handle.frame.midY.isFinite }, "the handle is laid out")
        // Fixed points: a coordinate on the handle re-finds it mid-drag, and a moving row has no frame.
        let origin = app.windows.firstMatch.coordinate(withNormalizedOffset: .zero)
        let from = origin.withOffset(CGVector(dx: handle.frame.midX, dy: handle.frame.midY))
        let to = origin.withOffset(CGVector(dx: upNext.frame.midX, dy: upNext.frame.minY + upNext.frame.height * 0.2))
        from.press(forDuration: 0.3, thenDragTo: to, withVelocity: .slow, thenHoldForDuration: 0.3)
        XCTAssertTrue(waitUntil { sound.frame.minY < upNext.frame.minY }, "dragged above Up Next")
        capture("41-tab-order")
        app.closeSettings()
        let bar = app.tabBars.firstMatch
        XCTAssertTrue(bar.appears(timeout: 5))
        XCTAssertEqual(bar.buttons.allElementsBoundByIndex.map(\.label), ["Podcasts", "Sound", "Up Next", "Downloads"])
        // Each tab opens its own screen, not the one that used to sit there.
        bar.buttons["Sound"].tap()
        XCTAssertTrue(app.buttons["sound-play"].appears(timeout: 5), "Sound's tab shows Sound")
        bar.buttons["Up Next"].tap()
        XCTAssertTrue(app.staticTexts["Nothing Up Next"].appears(timeout: 5), "Up Next's tab shows Up Next")
        bar.buttons["Downloads"].tap()
        XCTAssertTrue(app.navigationBars["Downloads"].appears(timeout: 5), "Downloads' tab shows Downloads")

        // Steps, once pinned, shows the week.
        bar.buttons["Podcasts"].tap()
        XCTAssertFalse(bar.buttons["Steps"].exists)
        openMenu(app, "Settings")
        openTabBar(app)
        flipTab(app.switches["settings-tab-steps"])
        app.closeSettings()
        XCTAssertTrue(bar.buttons["Steps"].appears(timeout: 5))
        bar.buttons["Steps"].tap()
        let total = app.staticTexts["steps-selected"]
        XCTAssertTrue(total.appears(timeout: 5))
        let day = app.staticTexts["steps-selected-day"]
        XCTAssertEqual(day.label, "Last 7 days")
        XCTAssertTrue(app.staticTexts["DAILY AVERAGE"].exists)
        let average = total.label
        XCTAssertNotEqual(average, "4,212", "not today's count")
        let chart = app.descendants(matching: .any)["steps-chart"]
        let bars = chart.descendants(matching: .any).matching(NSPredicate(format: "value ENDSWITH ' steps'"))
        XCTAssertEqual(bars.count, 7)
        XCTAssertTrue(chart.descendants(matching: .any)["Goal line"].exists, "the 10,000-step line")
        XCTAssertFalse(app.staticTexts["Goal"].exists, "no label over the caption")
        XCTAssertTrue(chart.descendants(matching: .any)["Average"].exists, "the average line")
        capture("40-steps")
        // The rightmost bar: today.
        let today = bars.element(boundBy: 6)
        today.tap()
        XCTAssertTrue(waitUntil { day.label.hasPrefix("Today") }, day.label)
        XCTAssertEqual(total.label, "4,212")
        XCTAssertTrue(app.staticTexts["TOTAL"].exists)
        today.tap()
        XCTAssertTrue(waitUntil { day.label == "Last 7 days" }, day.label)
        XCTAssertEqual(total.label, average)
        // The leftmost bar: six days ago.
        chart.coordinate(withNormalizedOffset: CGVector(dx: 0.06, dy: 0.5)).tap()
        XCTAssertTrue(waitUntil { day.label != "Last 7 days" && !day.label.hasPrefix("Today") }, day.label)
        XCTAssertNotEqual(total.label, average)
        // A drag moves the selection without clearing it.
        let oldest = day.label
        chart.coordinate(withNormalizedOffset: CGVector(dx: 0.06, dy: 0.5))
            .press(forDuration: 0.1, thenDragTo: chart.coordinate(withNormalizedOffset: CGVector(dx: 0.4, dy: 0.5)))
        XCTAssertTrue(waitUntil { day.label != oldest }, day.label)
        XCTAssertNotEqual(day.label, "Last 7 days")
        XCTAssertFalse(day.label.hasPrefix("Today"), day.label)
        capture("43-steps-selected")
    }

    /// Off at first; switched on, it charts the week under the daily
    /// average. A tap on a bar shows that day; a second tap on it goes back;
    /// a drag moves between days.

    /// Settings' Steps screen: off at first, with no key to choose; on, a
    /// key, a scale and a sound, named back on Settings.
    func testTheStepsBarsCanBeAnInstrument() {
        let app = launch()
        openMenu(app, "Settings")
        let link = app.buttons["settings-steps"]
        for _ in 0..<6 where !link.isHittable { app.swipeUp() }
        link.tap()
        let toggle = app.switches["settings-thumb-piano"]
        XCTAssertTrue(toggle.appears(timeout: 5))
        XCTAssertEqual(toggle.value as? String, "0", "off by default")
        XCTAssertFalse(app.buttons["settings-piano-key"].exists)
        flip(toggle)
        let key = app.buttons["settings-piano-key"]
        XCTAssertTrue(key.appears(timeout: 5))
        key.tap()
        XCTAssertTrue(app.buttons["D"].appears(timeout: 5))
        app.buttons["D"].tap()
        app.buttons["Minor"].tap()
        let sound = app.buttons["settings-piano-sound"]
        XCTAssertTrue(waitUntil { sound.label.contains("Balafon") || (sound.value as? String) == "Balafon" }, "balafon by default: \(sound.label)")
        sound.tap()
        XCTAssertTrue(app.buttons["Rock Organ"].appears(timeout: 5))
        XCTAssertTrue(app.buttons["Pipe Organ"].exists)
        capture("92-piano-sounds")
        app.buttons["Rock Organ"].tap()
        capture("75-steps-instrument")
        app.navigationBars.buttons.element(boundBy: 0).tap()
        XCTAssertTrue(waitUntil { link.label.contains("Rock Organ in D Minor") }, link.label)
        // Touching a bar plays it; leaving Steps, for a tab or the home
        // screen, stops the engine.
        openTabBar(app)
        flipTab(app.switches["settings-tab-steps"])
        app.closeSettings()
        let tabs = app.tabBars.firstMatch
        XCTAssertTrue(tabs.buttons["Steps"].appears(timeout: 5))
        tabs.buttons["Steps"].tap()
        let piano = app.descendants(matching: .any)["steps-piano"]
        XCTAssertTrue(piano.appears(timeout: 5))
        XCTAssertEqual(piano.value as? String, "stopped")
        let bar = app.descendants(matching: .any)["steps-chart"].descendants(matching: .any)
            .matching(NSPredicate(format: "value ENDSWITH ' steps'")).element(boundBy: 3)
        bar.tap()
        XCTAssertTrue(waitUntil { piano.value as? String == "playing" }, "\(piano.value ?? "")")
        tabs.buttons["Podcasts"].tap()
        tabs.buttons["Steps"].tap()
        XCTAssertTrue(waitUntil { piano.value as? String == "stopped" }, "another tab: \(piano.value ?? "")")
        bar.tap()
        XCTAssertTrue(waitUntil { piano.value as? String == "playing" }, "\(piano.value ?? "")")
        XCUIDevice.shared.press(.home)
        app.activate()
        XCTAssertTrue(waitUntil { piano.value as? String == "stopped" }, "backgrounded: \(piano.value ?? "")")
    }

    /// Every tab's menu opens with Settings and About; a tab's own items follow.
    func testEveryTabHasSettingsAndAbout() {
        let app = launch()
        let bar = app.tabBars.firstMatch
        XCTAssertTrue(bar.appears(timeout: 10))
        let tabs = bar.buttons.allElementsBoundByIndex.map(\.label)
        XCTAssertGreaterThan(tabs.count, 1)
        for tab in tabs where tab != "Podcasts" {
            bar.buttons[tab].tap()
            let menu = app.buttons["\(tab) Menu"]
            XCTAssertTrue(menu.appears(timeout: 5), tab)
            menu.tap()
            XCTAssertTrue(app.buttons["About"].appears(timeout: 5), tab)
            app.buttons["Settings"].tap()
            XCTAssertTrue(app.buttons["settings-playback"].appears(timeout: 5), "\(tab): Settings didn't open")
            app.closeSettings()
        }
        // One menu serves every tab; About opens from it like Settings does.
        let menu = app.buttons["\(tabs.last { $0 != "Podcasts" }!) Menu"]
        XCTAssertTrue(menu.appears(timeout: 5))
        menu.tap()
        app.buttons["About"].tap()
        XCTAssertTrue(app.staticTexts["about-version"].appears(timeout: 5), "About didn't open")
        // About goes back from the top left, as Settings does.
        let close = app.buttons["about-close"]
        XCTAssertTrue(close.exists, "no back at the top left")
        XCTAssertLessThan(close.frame.midX, app.windows.firstMatch.frame.midX, "back at \(close.frame)")
        XCTAssertFalse(app.navigationBars.buttons["Done"].exists, "About still has Done")
        close.tap()
        XCTAssertTrue(close.disappears(timeout: 5), "About didn't close")
    }


    /// Without reloads, a press this long opens Settings.
    func testSettingsOpensFromALongPress() {
        let app = launch()
        pressSettings(app, in: "library-menu")
    }

    /// A refresh or a download landing while a finger is on the menu.
    func testSettingsOpensWhileTheLibraryReloads() {
        let app = launch(["-demoReload"])
        pressSettings(app, in: "library-menu")
    }

    func testSettingsOpensWhileAFolderAndPodcastReload() {
        let app = launch(["-demoReload"])
        for (title, menu) in [("News", "folder-menu"), ("Morning Brief", "podcast-menu")] {
            let row = app.descendants(matching: .any).matching(NSPredicate(format: "label BEGINSWITH %@", title)).firstMatch
            XCTAssertTrue(row.appears(timeout: 10))
            row.tap()
            pressSettings(app, in: menu)
            app.closeSettings()
        }
    }

    func testEarlyNoReload() { early(launch()) }
    func testEarlyReload() { early(launch(["-demoReload"])) }
    func testEarlyFastReload() { early(launch(["-demoReload", "-demoFast"])) }

    private func early(_ app: XCUIApplication) {
        XCTAssertTrue(app.buttons["library-menu"].appears(timeout: 10))
        app.buttons["library-menu"].tap()
        app.coordinate(withNormalizedOffset: .zero).withOffset(CGVector(dx: 269, dy: 93)).press(forDuration: 1.2)
        XCTAssertTrue(app.buttons["settings-close"].appears(timeout: 5), "Settings didn't open")
    }

    /// Holds Settings through at least two of `-demoReload`'s reloads.
    private func pressSettings(_ app: XCUIApplication, in menu: String) {
        XCTAssertTrue(app.buttons[menu].appears(timeout: 10))
        app.buttons[menu].tap()
        let settings = app.buttons["Settings"]
        XCTAssertTrue(settings.appears(timeout: 5))
        settings.press(forDuration: 1.2)
        XCTAssertTrue(app.buttons["settings-close"].appears(timeout: 5), "Settings didn't open")
    }

    /// One of Settings' screens, from Settings.
    private func openSetting(_ app: XCUIApplication, _ link: String) {
        let button = app.buttons[link]
        XCTAssertTrue(button.appears(timeout: 5), link)
        button.tap()
    }

    private func back(_ app: XCUIApplication) {
        app.navigationBars.buttons.element(boundBy: 0).tap()
    }

    /// Settings' Tab Bar screen, from Settings.
    private func openTabBar(_ app: XCUIApplication) {
        let link = app.buttons["settings-tab-bar"]
        for _ in 0..<6 where !link.isHittable { app.swipeUp() }
        link.tap()
        XCTAssertTrue(app.switches["settings-tab-sound"].appears(timeout: 5))
    }

    private func waitUntil(timeout: TimeInterval = 5, _ condition: () -> Bool) -> Bool {
        let end = Date.now.addingTimeInterval(timeout)
        while Date.now < end {
            if condition() { return true }
            _ = XCTWaiter.wait(for: [XCTestExpectation(description: "poll")], timeout: 0.25)
        }
        return condition()
    }

    /// The switch sits at the row's trailing edge; the label doesn't toggle it.
    /// On the Tab Bar screen a drag handle takes that edge, so its switch is further in.
    private func flip(_ toggle: XCUIElement, at dx: CGFloat = 0.93) {
        let before = toggle.value as? String
        toggle.coordinate(withNormalizedOffset: CGVector(dx: dx, dy: 0.5)).tap()
        XCTAssertNotEqual(toggle.value as? String, before, "\(toggle.identifier) flipped")
    }

    private func flipTab(_ toggle: XCUIElement) { flip(toggle, at: 0.79) }

    private func openMenu(_ app: XCUIApplication, _ item: String) {
        XCTAssertTrue(app.buttons["library-menu"].appears(timeout: 10))
        app.buttons["library-menu"].tap()
        XCTAssertTrue(app.buttons[item].appears(timeout: 5))
        app.buttons[item].tap()
    }


    /// The library's title. iOS 26 also tags the toolbar item that holds it
    /// with its identifier: two elements, one frame and label, one title on
    /// screen. testTheLibraryTitleAppearsOnceAtTheLeadingEdge checks that
    /// every TippyCasts sits inside this one.
    private func libraryTitle(_ app: XCUIApplication) -> XCUIElement {
        app.descendants(matching: .any).matching(identifier: "library-title").firstMatch
    }

    /// The seeded demo library, animations off.
    private func launch(_ extra: [String] = []) -> XCUIApplication {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo", "-noAnimations"] + extra
        app.launch()
        return app
    }

    private func capture(_ screen: String) {
        _ = XCTWaiter.wait(for: [XCTestExpectation(description: "settle")], timeout: 1)
        let attachment = XCTAttachment(data: XCUIScreen.main.screenshot().pngRepresentation, uniformTypeIdentifier: "public.png")
        attachment.name = "Podcasts-\(screen)"
        attachment.lifetime = .keepAlways
        add(attachment)
    }
}
