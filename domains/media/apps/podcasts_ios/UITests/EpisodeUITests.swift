import XCTest

/// Tapping an episode opens its sheet; the row's own button plays. How the
/// show notes render is in ShowNotesTests.
final class EpisodeUITests: XCTestCase {
    override func setUpWithError() throws {
        continueAfterFailure = false
    }

    func testTappingAnEpisodeOpensItsDetailsWithoutPlaying() {
        let app = openNightSky()

        row("Episode 6", in: app).tap()
        let sheet = app.descendants(matching: .any)["episode-sheet"]
        XCTAssertTrue(sheet.waitForExistence(timeout: 5))
        XCTAssertTrue(containing("What we got wrong last time", in: app).exists, "show notes")
        XCTAssertTrue(app.links["demo.invalid/notes"].exists, "a link in the notes stays a link")
        XCTAssertTrue(sheet.buttons["Download"].exists)
        XCTAssertTrue(sheet.buttons["Mark Played"].exists)
        XCTAssertTrue(sheet.buttons["Transcript"].exists)
        XCTAssertTrue(sheet.buttons["Play"].exists, "opening an episode doesn't play it")
        capture("15-episode")

        sheet.buttons["Mark Played"].tap()
        XCTAssertTrue(sheet.buttons["Mark Unplayed"].waitForExistence(timeout: 5))
        sheet.buttons["Mark Unplayed"].tap()

        sheet.buttons["Play"].tap()
        XCTAssertTrue(sheet.buttons["Pause"].waitForExistence(timeout: 5), "the sheet's button follows the player")
        sheet.buttons["Pause"].tap()
    }

    func testTheRowsPlayButtonPlaysWithoutOpeningTheSheet() {
        let app = openNightSky()

        let play = app.buttons.matching(NSPredicate(format: "label BEGINSWITH %@", "Play Episode 6")).firstMatch
        XCTAssertTrue(play.waitForExistence(timeout: 5))
        play.tap()
        let playing = app.staticTexts["mini-player-title"]
        XCTAssertTrue(playing.waitForExistence(timeout: 5))
        XCTAssertTrue(playing.label.hasPrefix("Episode 6"), playing.label)
        XCTAssertFalse(app.descendants(matching: .any)["episode-sheet"].exists)
        app.buttons["Pause"].firstMatch.tap()
    }

    /// The play button sits at the row's trailing edge and the open target
    /// reaches it, so no part of a short-titled row is dead.
    func testTheWholeRowUpToThePlayButtonOpensTheEpisode() {
        let app = openNightSky()

        let open = row("Episode 6", in: app)
        let play = app.buttons.matching(NSPredicate(format: "label BEGINSWITH %@", "Play Episode 6")).firstMatch
        XCTAssertTrue(play.waitForExistence(timeout: 5))
        let edge = app.windows.firstMatch.frame.maxX
        XCTAssertGreaterThan(play.frame.maxX, edge - 40, "play: \(play.frame) window edge: \(edge)")
        XCTAssertGreaterThanOrEqual(open.frame.maxX, play.frame.minX - 16, "open: \(open.frame) play: \(play.frame)")
    }

    /// In Downloads a row moves or goes as its download changes; the sheet
    /// stays put while it does.
    func testRemovingADownloadFromDownloadsKeepsTheSheetOpen() {
        let app = openNightSky()

        row("Episode 6", in: app).tap()
        let sheet = app.descendants(matching: .any)["episode-sheet"]
        XCTAssertTrue(sheet.waitForExistence(timeout: 5))
        sheet.buttons["Download"].tap()
        XCTAssertTrue(sheet.buttons["Remove Download"].waitForExistence(timeout: 5))
        app.buttons["Done"].tap()
        XCTAssertTrue(sheet.waitForNonExistence(timeout: 5))

        app.navigationBars.buttons.element(boundBy: 0).tap()
        app.tabBars.buttons["Downloads"].tap()
        // demo.invalid never resolves, so it waits in Downloading.
        XCTAssertTrue(row("Episode 6", in: app).waitForExistence(timeout: 5))
        row("Episode 6", in: app).tap()
        XCTAssertTrue(sheet.waitForExistence(timeout: 5))
        sheet.buttons["Remove Download"].tap()
        XCTAssertTrue(sheet.buttons["Download"].waitForExistence(timeout: 5), "the sheet outlives its row")
        XCTAssertFalse(row("Episode 6", in: app).exists, "the row is gone from Downloads")
    }

    func testSongAndEpisodeShareUpNext() {
        let app = openNightSky()
        row("Episode 5", in: app).press(forDuration: 1)
        XCTAssertTrue(app.buttons["Play Last"].waitForExistence(timeout: 5))
        app.buttons["Play Last"].tap()
        app.navigationBars.buttons.element(boundBy: 0).tap()
        XCTAssertTrue(app.buttons["library-menu"].waitForExistence(timeout: 5))
        app.buttons["library-menu"].tap()
        XCTAssertTrue(app.buttons["Music"].waitForExistence(timeout: 5))
        app.buttons["Music"].tap()
        let album = app.buttons["music-group-1"].firstMatch
        XCTAssertTrue(album.waitForExistence(timeout: 15))
        album.tap()
        let song = app.buttons["song-2"]
        XCTAssertTrue(song.waitForExistence(timeout: 5))
        song.press(forDuration: 1)
        XCTAssertTrue(app.buttons["Play Next"].waitForExistence(timeout: 5))
        capture("52-song-actions")
        app.buttons["Play Next"].tap()

        app.tabBars.buttons["Sound"].tap()
        let pink = app.sliders["sound-level-pink"]
        XCTAssertTrue(pink.waitForExistence(timeout: 5))
        pink.adjust(toNormalizedSliderPosition: 0.6)
        let last = app.buttons["sound-last"]
        if !last.isHittable { app.swipeUp() }
        XCTAssertTrue(last.waitForExistence(timeout: 5))
        last.tap()
        app.tabBars.buttons["Up Next"].tap()
        let rows = app.buttons.matching(identifier: "up-next-row")
        XCTAssertTrue(rows.element(boundBy: 1).waitForExistence(timeout: 5))
        XCTAssertTrue(rows.firstMatch.label.contains("Golden Hour"))
        XCTAssertTrue(rows.element(boundBy: 1).label.contains("Episode 5"))
        XCTAssertTrue(rows.element(boundBy: 2).label.contains("Pink Noise"))
        capture("53-mixed-up-next")
        let options = app.buttons["up-next-options"].firstMatch
        options.tap()
        let playlists = app.buttons["Playlists"].firstMatch
        XCTAssertTrue(playlists.waitForExistence(timeout: 5))
        playlists.tap()
        let save = app.buttons["save-up-next"]
        XCTAssertTrue(save.waitForExistence(timeout: 5))
        save.tap()
        let field = app.textFields["playlist-name"]
        XCTAssertTrue(field.waitForExistence(timeout: 5))
        field.tap()
        field.typeText("Evening")
        capture("61-new-playlist")
        app.buttons["playlist-save"].tap()
        let play = app.buttons["Play Evening"]
        XCTAssertTrue(play.waitForExistence(timeout: 5))
        capture("62-playlists")
        app.buttons["Done"].tap()
        XCTAssertTrue(options.waitForExistence(timeout: 5))
        options.tap()
        let clear = app.buttons["Clear Up Next"]
        XCTAssertTrue(clear.waitForExistence(timeout: 5))
        capture("63-queue-options")
        clear.tap()
        let confirm = app.buttons["Clear All"]
        XCTAssertTrue(confirm.waitForExistence(timeout: 5))
        capture("64-clear-up-next")
        app.buttons["Cancel"].tap()
        XCTAssertEqual(rows.count, 3)
        options.tap()
        XCTAssertTrue(clear.waitForExistence(timeout: 5))
        clear.tap()
        XCTAssertTrue(confirm.waitForExistence(timeout: 5))
        confirm.tap()
        XCTAssertTrue(app.staticTexts["Nothing Up Next"].waitForExistence(timeout: 5))

        // Play must restore the saved copy even after clearing the live queue.
        options.tap()
        XCTAssertTrue(playlists.waitForExistence(timeout: 5))
        XCTAssertFalse(clear.exists)
        playlists.tap()
        XCTAssertTrue(play.waitForExistence(timeout: 5))
        play.tap()
        let next = app.buttons["Next Song"]
        XCTAssertTrue(next.waitForExistence(timeout: 8))
        capture("54-song-before-episode")
        next.tap()
        let title = app.staticTexts["mini-player-title"]
        XCTAssertTrue(title.waitForExistence(timeout: 8))
        XCTAssertTrue(title.label.hasPrefix("Episode 5"))
    }

    func testQueueingEpisodesAndSettingASleepTimer() {
        let app = openNightSky()

        app.buttons.matching(NSPredicate(format: "label BEGINSWITH %@", "Play Episode 6")).firstMatch.tap()
        let miniPlayer = app.staticTexts["mini-player-title"]
        XCTAssertTrue(miniPlayer.waitForExistence(timeout: 5))

        let next = app.buttons["Play Next"]
        let last = app.buttons["Play Last"]
        row("Episode 5", in: app).press(forDuration: 1)
        XCTAssertTrue(next.waitForExistence(timeout: 5))
        XCTAssertTrue(last.waitForExistence(timeout: 5))
        capture("26-play-next")
        next.tap()
        row("Episode 4", in: app).press(forDuration: 1)
        XCTAssertTrue(last.waitForExistence(timeout: 5))
        last.tap()
        row("Episode 3", in: app).press(forDuration: 1)
        XCTAssertTrue(next.waitForExistence(timeout: 5))
        next.tap()

        miniPlayer.tap()
        // The player's, not the tab bar's.
        XCTAssertTrue(app.buttons["player-up-next"].waitForExistence(timeout: 5))
        XCTAssertTrue(app.buttons["Skip Back 15 Seconds"].exists)
        XCTAssertTrue(app.buttons["Skip Forward 30 Seconds"].exists)
        XCTAssertTrue(app.sliders["Playback Position"].exists)
        app.buttons["player-up-next"].tap()
        let queued = app.buttons.matching(identifier: "up-next-row")
        XCTAssertTrue(queued.firstMatch.waitForExistence(timeout: 5))
        XCTAssertEqual((0..<queued.count).map { String(queued.element(boundBy: $0).label.prefix(9)) },
                       ["Episode 3", "Episode 5", "Episode 4"], "next goes first, last goes last")
        capture("27-up-next")
        app.buttons["Done"].tap()

        let sleep = app.buttons["sleep-timer"]
        XCTAssertEqual(sleep.value as? String, "Off")
        sleep.tap()
        for option in ["5 Minutes", "15 Minutes", "30 Minutes", "End of Episode"] {
            XCTAssertTrue(app.buttons[option].waitForExistence(timeout: 5), option)
        }
        capture("28-sleep-timer")
        app.buttons["15 Minutes"].tap()
        XCTAssertEqual(sleep.value as? String, "On")
        capture("29-player")
        sleep.tap()
        app.buttons["End of Episode"].tap()
        XCTAssertEqual(sleep.value as? String, "End of Episode")
    }

    /// Each tab keeps its place: a podcast left open is open on return, and the
    /// mini player shows on the other tab meanwhile.
    func testSwitchingTabsKeepsThePodcastOpenAndThePlayer() {
        let app = openNightSky()
        app.buttons.matching(NSPredicate(format: "label BEGINSWITH %@", "Play Episode 6")).firstMatch.tap()
        XCTAssertTrue(app.staticTexts["mini-player-title"].waitForExistence(timeout: 5))
        app.tabBars.buttons["Downloads"].tap()
        XCTAssertTrue(app.navigationBars["Downloads"].waitForExistence(timeout: 5))
        XCTAssertTrue(app.staticTexts["mini-player-title"].exists, "no mini player on another tab")
        app.tabBars.buttons["Podcasts"].tap()
        XCTAssertTrue(row("Episode 6", in: app).waitForExistence(timeout: 5), "the podcast closed")
    }

    func testSoundLeavesTheEpisodePlaying() {
        let app = openNightSky()
        app.buttons.matching(NSPredicate(format: "label BEGINSWITH %@", "Play Episode 6")).firstMatch.tap()
        XCTAssertTrue(app.staticTexts["mini-player-title"].waitForExistence(timeout: 5))
        app.tabBars.buttons["Sound"].tap()
        let white = app.sliders["sound-level-white"]
        XCTAssertTrue(white.waitForExistence(timeout: 5))
        white.adjust(toNormalizedSliderPosition: 0.2)
        let play = app.buttons["sound-play"]
        play.tap()
        XCTAssertEqual(play.label, "Stop")
        XCTAssertTrue(app.buttons["Pause"].exists, "the episode keeps playing under Sound")
        play.tap()
        XCTAssertEqual(play.label, "Play")
        XCTAssertTrue(app.buttons["Pause"].exists, "stopping Sound leaves the episode alone")
    }

    private func row(_ title: String, in app: XCUIApplication) -> XCUIElement {
        app.buttons.matching(identifier: "episode-row").matching(NSPredicate(format: "label CONTAINS %@", title)).firstMatch
    }

    private func openNightSky() -> XCUIApplication {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo", "-noAnimations"]
        app.launch()
        XCTAssertTrue(containing("Night Sky", in: app).waitForExistence(timeout: 10))
        containing("Night Sky", in: app).tap()
        XCTAssertTrue(containing("Episode 6", in: app).waitForExistence(timeout: 5))
        return app
    }

    /// Rows combine their texts into one label, so match within it.
    private func containing(_ text: String, in app: XCUIApplication) -> XCUIElement {
        app.descendants(matching: .any).matching(NSPredicate(format: "label CONTAINS %@", text)).firstMatch
    }

    private func capture(_ screen: String) {
        _ = XCTWaiter.wait(for: [XCTestExpectation(description: "settle")], timeout: 1)
        let attachment = XCTAttachment(data: XCUIScreen.main.screenshot().pngRepresentation, uniformTypeIdentifier: "public.png")
        attachment.name = "Podcasts-\(screen)"
        attachment.lifetime = .keepAlways
        add(attachment)
    }
}
