import XCTest

/// Tapping an episode opens its sheet; the row's own button plays. How the
/// show notes render is in ShowNotesTests.
final class EpisodeUITests: XCTestCase {
    override func setUpWithError() throws {
        continueAfterFailure = false
    }

    func testAnEpisodesSheetPlaysMarksAndDownloads() {
        let app = openNightSky()

        // Tapping an episode opens its details without playing.
        row("Episode 6", in: app).tap()
        let sheet = app.descendants(matching: .any)["episode-sheet"]
        XCTAssertTrue(sheet.appears(timeout: 5))
        XCTAssertTrue(containing("What we got wrong last time", in: app).exists, "show notes")
        XCTAssertTrue(app.links["demo.invalid/notes"].exists, "a link in the notes stays a link")
        XCTAssertTrue(sheet.buttons["Download"].exists)
        XCTAssertTrue(sheet.buttons["Mark Played"].exists)
        XCTAssertTrue(sheet.buttons["Transcript"].exists)
        XCTAssertTrue(sheet.buttons["Play"].exists, "opening an episode doesn't play it")
        capture("15-episode")

        sheet.buttons["Mark Played"].tap()
        XCTAssertTrue(sheet.buttons["Mark Unplayed"].appears(timeout: 5))
        sheet.buttons["Mark Unplayed"].tap()

        sheet.buttons["Play"].tap()
        XCTAssertTrue(sheet.buttons["Pause"].appears(timeout: 5), "the sheet's button follows the player")
        sheet.buttons["Pause"].tap()

        // Removing the download from Downloads keeps the sheet open.
        sheet.buttons["Download"].tap()
        XCTAssertTrue(sheet.buttons["Remove Download"].appears(timeout: 5))
        XCTAssertFalse(app.navigationBars.buttons["Done"].exists, "the episode sheet still has Done")
        app.closeSheet("episode-close")
        XCTAssertTrue(sheet.disappears(timeout: 5))

        app.navigationBars.buttons.element(boundBy: 0).tap()
        app.tabBars.buttons["Downloads"].tap()
        // demo.invalid never resolves, so it waits in Downloading.
        XCTAssertTrue(row("Episode 6", in: app).appears(timeout: 5))
        row("Episode 6", in: app).tap()
        XCTAssertTrue(sheet.appears(timeout: 5))
        sheet.buttons["Remove Download"].tap()
        XCTAssertTrue(sheet.buttons["Download"].appears(timeout: 5), "the sheet outlives its row")
        XCTAssertFalse(row("Episode 6", in: app).exists, "the row is gone from Downloads")
    }


    /// The play button sits at the row's trailing edge and the open target
    /// reaches it, so no part of a short-titled row is dead.
    /// One launch: the row's play button, then the episode it plays across tabs.
    func testTheRowsPlayButtonPlaysAndTheEpisodeFollowsAcrossTabs() {
        let app = openNightSky()

        // The whole row opens the episode, up to a play button at the edge.
        let open = row("Episode 6", in: app)
        let play = app.buttons.matching(NSPredicate(format: "label BEGINSWITH %@", "Play Episode 6")).firstMatch
        XCTAssertTrue(play.appears(timeout: 5))
        let edge = app.windows.firstMatch.frame.maxX
        XCTAssertGreaterThan(play.frame.maxX, edge - 40, "play: \(play.frame) window edge: \(edge)")
        XCTAssertGreaterThanOrEqual(open.frame.maxX, play.frame.minX - 16, "open: \(open.frame) play: \(play.frame)")

        // That button plays without opening the sheet.
        play.tap()
        let playing = app.staticTexts["mini-player-title"]
        XCTAssertTrue(playing.appears(timeout: 5))
        XCTAssertTrue(playing.label.hasPrefix("Episode 6"), playing.label)
        XCTAssertFalse(app.descendants(matching: .any)["episode-sheet"].exists)

        // Another tab keeps the player, and the podcast stays open behind it.
        app.tabBars.buttons["Downloads"].tap()
        XCTAssertTrue(app.navigationBars["Downloads"].appears(timeout: 5))
        XCTAssertTrue(playing.exists, "no mini player on another tab")
        app.tabBars.buttons["Podcasts"].tap()
        XCTAssertTrue(row("Episode 6", in: app).appears(timeout: 5), "the podcast closed")

        // Sound plays alongside the episode, and stopping it leaves the episode alone.
        app.tabBars.buttons["Sound"].tap()
        let white = app.sliders["sound-level-white"]
        XCTAssertTrue(white.appears(timeout: 5))
        white.adjust(toNormalizedSliderPosition: 0.2)
        let sound = app.buttons["sound-play"]
        sound.tap()
        XCTAssertEqual(sound.label, "Stop")
        XCTAssertTrue(app.buttons["Pause"].exists, "the episode keeps playing under Sound")
        sound.tap()
        XCTAssertEqual(sound.label, "Play")
        XCTAssertTrue(app.buttons["Pause"].exists, "stopping Sound leaves the episode alone")
    }

    /// In Downloads a row moves or goes as its download changes; the sheet
    /// stays put while it does.

    func testSongAndEpisodeShareUpNext() {
        let app = openNightSky()
        row("Episode 5", in: app).press(forDuration: 1)
        XCTAssertTrue(app.buttons["Play Last"].appears(timeout: 5))
        app.buttons["Play Last"].tap()
        app.navigationBars.buttons.element(boundBy: 0).tap()
        XCTAssertTrue(app.buttons["library-menu"].appears(timeout: 5))
        app.buttons["library-menu"].tap()
        XCTAssertTrue(app.buttons["Music"].appears(timeout: 5))
        app.buttons["Music"].tap()
        let album = app.buttons["music-group-1"].firstMatch
        XCTAssertTrue(album.appears(timeout: 15))
        album.tap()
        let song = app.buttons["song-2"]
        XCTAssertTrue(song.appears(timeout: 5))
        song.press(forDuration: 1)
        XCTAssertTrue(app.buttons["Play Next"].appears(timeout: 5))
        capture("52-song-actions")
        app.buttons["Play Next"].tap()

        app.tabBars.buttons["Sound"].tap()
        let pink = app.sliders["sound-level-pink"]
        XCTAssertTrue(pink.appears(timeout: 5))
        pink.adjust(toNormalizedSliderPosition: 0.6)
        let last = app.buttons["sound-last"]
        if !last.isHittable { app.swipeUp() }
        XCTAssertTrue(last.appears(timeout: 5))
        last.tap()
        app.tabBars.buttons["Up Next"].tap()
        let rows = app.buttons.matching(identifier: "up-next-row")
        XCTAssertTrue(rows.element(boundBy: 1).appears(timeout: 5))
        XCTAssertTrue(rows.firstMatch.label.contains("Golden Hour"))
        XCTAssertTrue(rows.element(boundBy: 1).label.contains("Episode 5"))
        XCTAssertTrue(rows.element(boundBy: 2).label.contains("Pink Noise"))
        capture("53-mixed-up-next")
        // One menu: Clear Up Next is in the tab's own, under Settings and About.
        let options = app.buttons["up_next-menu"].firstMatch
        XCTAssertFalse(app.buttons["Queue Options"].exists, "a second menu on Up Next")
        XCTAssertFalse(app.buttons["up-next-clear"].exists, "the tab's Clear Up Next is in its menu")
        let playlists = app.buttons["mixed-playlists"].firstMatch
        XCTAssertTrue(playlists.appears(timeout: 5))
        playlists.tap()
        let save = app.buttons["save-up-next"]
        XCTAssertTrue(save.appears(timeout: 5))
        save.tap()
        let field = app.textFields["playlist-name"]
        XCTAssertTrue(field.appears(timeout: 5))
        field.tap()
        field.typeText("Evening")
        capture("61-new-playlist")
        app.buttons["playlist-save"].tap()
        let play = app.buttons["Play Evening"]
        XCTAssertTrue(play.appears(timeout: 5))
        capture("62-playlists")
        app.closeSheet("playlists-close")
        XCTAssertTrue(options.appears(timeout: 5))
        options.tap()
        let clear = app.buttons["Clear Up Next"]
        XCTAssertTrue(clear.appears(timeout: 5))
        XCTAssertTrue(app.buttons["Settings"].exists, "the tab's menu, not a second one")
        capture("63-queue-options")
        clear.tap()
        let confirm = app.buttons["Clear All"]
        XCTAssertTrue(confirm.appears(timeout: 5))
        capture("64-clear-up-next")
        app.buttons["Cancel"].tap()
        XCTAssertEqual(rows.count, 3)
        options.tap()
        XCTAssertTrue(clear.appears(timeout: 5))
        clear.tap()
        XCTAssertTrue(confirm.appears(timeout: 5))
        confirm.tap()
        XCTAssertTrue(app.staticTexts["Nothing Up Next"].appears(timeout: 5))

        // Play must restore the saved copy even after clearing the live queue.
        XCTAssertTrue(playlists.appears(timeout: 5))
        playlists.tap()
        XCTAssertTrue(play.appears(timeout: 5))
        play.tap()
        let next = app.buttons["Next Song"]
        XCTAssertTrue(next.appears(timeout: 8))
        capture("54-song-before-episode")
        next.tap()
        let title = app.staticTexts["mini-player-title"]
        XCTAssertTrue(title.appears(timeout: 8))
        XCTAssertTrue(title.label.hasPrefix("Episode 5"))
    }

    func testQueueingEpisodesAndSettingASleepTimer() {
        let app = openNightSky()

        app.buttons.matching(NSPredicate(format: "label BEGINSWITH %@", "Play Episode 6")).firstMatch.tap()
        let miniPlayer = app.staticTexts["mini-player-title"]
        XCTAssertTrue(miniPlayer.appears(timeout: 5))

        let next = app.buttons["Play Next"]
        let last = app.buttons["Play Last"]
        row("Episode 5", in: app).press(forDuration: 1)
        XCTAssertTrue(next.appears(timeout: 5))
        XCTAssertTrue(last.appears(timeout: 5))
        capture("26-play-next")
        next.tap()
        row("Episode 4", in: app).press(forDuration: 1)
        XCTAssertTrue(last.appears(timeout: 5))
        last.tap()
        row("Episode 3", in: app).press(forDuration: 1)
        XCTAssertTrue(next.appears(timeout: 5))
        next.tap()

        miniPlayer.tap()
        // The player's, not the tab bar's.
        XCTAssertTrue(app.buttons["player-up-next"].appears(timeout: 5))
        XCTAssertTrue(app.buttons["Skip Back 15 Seconds"].exists)
        XCTAssertTrue(app.buttons["Skip Forward 30 Seconds"].exists)
        XCTAssertTrue(app.sliders["Playback Position"].exists)
        app.buttons["player-up-next"].tap()
        let queued = app.buttons.matching(identifier: "up-next-row")
        XCTAssertTrue(queued.firstMatch.appears(timeout: 5))
        XCTAssertEqual((0..<queued.count).map { String(queued.element(boundBy: $0).label.prefix(9)) },
                       ["Episode 3", "Episode 5", "Episode 4"], "next goes first, last goes last")
        // No menu on the player's Up Next: Clear Up Next is a plain button that asks first.
        XCTAssertFalse(app.buttons["Queue Options"].exists, "a menu on Up Next")
        let clear = app.buttons["up-next-clear"]
        XCTAssertTrue(clear.exists, "no Clear Up Next")
        capture("27-up-next")
        clear.tap()
        XCTAssertTrue(app.buttons["Clear All"].appears(timeout: 5), "Clear Up Next didn't ask")
        app.buttons["Cancel"].tap()
        XCTAssertEqual(queued.count, 3, "cancelling kept the queue")
        app.closeSheet("up-next-close")

        let sleep = app.buttons["sleep-timer"]
        XCTAssertEqual(sleep.value as? String, "Off")
        sleep.tap()
        for option in ["5 Minutes", "15 Minutes", "30 Minutes", "End of Episode"] {
            XCTAssertTrue(app.buttons[option].appears(timeout: 5), option)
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


    /// A started episode says how much is left, in its row and its sheet, with a bar for how far.
    func testAStartedEpisodeShowsHowFarYouGot() {
        let app = openNightSky()
        let started = row("Episode 2", in: app)
        for _ in 0..<3 where !started.isHittable { app.swipeUp() }
        XCTAssertTrue(started.label.contains("22 min left"), started.label)
        XCTAssertTrue(row("Episode 6", in: app).exists)
        XCTAssertFalse(row("Episode 6", in: app).label.contains("left"), "an unstarted one shows its length")

        started.tap()
        let sheet = app.descendants(matching: .any)["episode-sheet"]
        XCTAssertTrue(sheet.appears(timeout: 5))
        XCTAssertTrue(containing("22 min left", in: app).exists, "the sheet's subtitle says what's left")
        let bar = app.progressIndicators["episode-listened"]
        XCTAssertTrue(bar.exists, "no bar for how far")
        XCTAssertEqual(bar.value as? String, "22 min left")
        capture("76-listened")
        app.closeSheet("episode-close")
        XCTAssertTrue(sheet.disappears(timeout: 5))

        row("Episode 6", in: app).tap()
        XCTAssertTrue(sheet.appears(timeout: 5))
        XCTAssertFalse(app.progressIndicators["episode-listened"].exists, "no bar for one not started")
    }

    private func row(_ title: String, in app: XCUIApplication) -> XCUIElement {
        app.buttons.matching(identifier: "episode-row").matching(NSPredicate(format: "label CONTAINS %@", title)).firstMatch
    }

    private func openNightSky() -> XCUIApplication {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo", "-demoList", "-noAnimations"]
        app.launch()
        XCTAssertTrue(containing("Night Sky", in: app).appears(timeout: 10))
        containing("Night Sky", in: app).tap()
        XCTAssertTrue(containing("Episode 6", in: app).appears(timeout: 5))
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
