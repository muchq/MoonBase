import XCTest

/// Drives the seeded `-demo` library through filing, and captures the
/// screens a PR description shows. Library rules are in PodcastKitTests.
final class FolderUITests: XCTestCase {
    override func setUpWithError() throws {
        continueAfterFailure = false
    }

    func testFilingPodcastsInAFolder() {
        let app = launch()

        XCTAssertTrue(text("Tech", in: app).appears(timeout: 10))
        XCTAssertTrue(text("Slow Cooking", in: app).exists, "unfiled podcasts follow the folders")
        capture("01-library")

        text("Tech", in: app).tap()
        XCTAssertTrue(text("Compile Time", in: app).appears(timeout: 5))
        capture("02-folder")

        app.buttons["folder-menu"].tap()
        // The same menu as every tab's: Settings and About first.
        XCTAssertTrue(app.buttons["Settings"].appears(timeout: 5), "the folder menu has Settings")
        XCTAssertTrue(app.buttons["About"].exists, "the folder menu has About")
        app.buttons["Add Podcasts…"].tap()
        XCTAssertTrue(text("Night Sky", in: app).appears(timeout: 5))
        text("Night Sky", in: app).tap()
        text("Trail Miles", in: app).tap()
        capture("03-add-podcasts")
        app.buttons["Add 2"].tap()
        XCTAssertTrue(text("Night Sky", in: app).appears(timeout: 5))
        XCTAssertTrue(text("Trail Miles", in: app).exists)

        text("Compile Time", in: app).tap()
        XCTAssertTrue(text("Two Engineers", in: app).appears(timeout: 5))
        capture("04-podcast")

        app.navigationBars.buttons.element(boundBy: 0).tap()
        app.navigationBars.buttons.element(boundBy: 0).tap()
        XCTAssertTrue(text("News", in: app).appears(timeout: 5))
        XCTAssertFalse(text("Night Sky", in: app).exists, "filed podcasts leave the unfiled list")
        text("News", in: app).swipeLeft()
        app.buttons["Delete Folder"].tap()
        XCTAssertTrue(text("Its podcasts stay in your library, unfiled.", in: app).appears(timeout: 5))
        capture("05-delete-folder")
    }


    /// One launch: folders reorder by dragging, podcasts reorder inside one, and Add Podcasts lists and searches.
    func testFoldersAndTheirPodcastsReorderAndAdd() {
        let app = launch()

        // Folders reorder by dragging, without edit mode.
        XCTAssertTrue(text("Comedy", in: app).appears(timeout: 10))
        XCTAssertFalse(app.buttons["Edit"].exists, "no edit mode: rows drag directly")
        XCTAssertLessThan(text("News", in: app).frame.minY, text("Comedy", in: app).frame.minY, "seeded order")
        drag(text("Comedy", in: app), onto: text("News", in: app), in: app) {
            text("Comedy", in: app).frame.minY < text("News", in: app).frame.minY
        }
        capture("07-reorder")
        XCTAssertLessThan(text("Comedy", in: app).frame.minY, text("News", in: app).frame.minY)

        // Podcasts reorder by dragging inside a folder.
        text("News", in: app).tap()
        XCTAssertTrue(text("World in Ten", in: app).appears(timeout: 5))
        assertOrder(["Morning Brief", "The Long Read", "World in Ten"], in: app)
        drag(text("World in Ten", in: app), onto: text("Morning Brief", in: app), in: app) {
            inOrder(["World in Ten", "Morning Brief", "The Long Read"], in: app)
        }
        capture("08-folder-drag")
        assertOrder(["World in Ten", "Morning Brief", "The Long Read"], in: app)
        app.navigationBars.buttons.element(boundBy: 0).tap()

        // Add Podcasts lists alphabetically and searches.
        XCTAssertTrue(text("Tech", in: app).appears(timeout: 5))
        text("Tech", in: app).tap()
        app.buttons["folder-menu"].tap()
        app.buttons["Add Podcasts…"].tap()
        XCTAssertTrue(text("Night Sky", in: app).appears(timeout: 5))
        assertOrder(["Dad Joke Theory", "Morning Brief", "Night Sky", "Slow Cooking"], in: app)
        XCTAssertTrue(app.descendants(matching: .any)["add-podcasts-pastel"].exists, "the gradient behind the list")

        let search = app.searchFields["Find a podcast"]
        search.tap()
        search.typeText("sky")
        XCTAssertTrue(text("Night Sky", in: app).appears(timeout: 5))
        XCTAssertFalse(text("Slow Cooking", in: app).exists)

        // Add stays in reach while searching, and counts picks from an earlier search.
        text("Night Sky", in: app).tap()
        XCTAssertTrue(app.buttons["Add 1"].appears(timeout: 5), "no Add button while searching")
        XCTAssertTrue(app.buttons["Add 1"].isHittable)
        capture("99-add-while-searching")
        search.typeText(String(repeating: XCUIKeyboardKey.delete.rawValue, count: 3) + "slow")
        XCTAssertTrue(text("Slow Cooking", in: app).appears(timeout: 5))
        text("Slow Cooking", in: app).tap()
        XCTAssertTrue(app.buttons["Add 2"].appears(timeout: 5), "a new search dropped the first pick")
        app.buttons["Add 2"].tap()
        XCTAssertTrue(app.navigationBars["Tech"].appears(timeout: 5))
        XCTAssertTrue(text("Night Sky", in: app).appears(timeout: 5))
        XCTAssertTrue(text("Slow Cooking", in: app).exists)
    }

    /// Button Shapes underlines Cancel and Add, which then need more room.
    func testButtonShapesGetsWiderBarButtons() {
        func widths(_ shapes: String) -> (cancel: CGFloat, add: CGFloat) {
            let app = launch([shapes])
            XCTAssertTrue(app.buttons["library-menu"].appears(timeout: 10))
            openFolder("Tech", in: app)
            pickNightSky(in: app)
            return (app.buttons["Cancel"].frame.width, app.buttons["Add 1"].frame.width)
        }
        let plain = widths("-noButtonShapes"), roomy = widths("-buttonShapes")
        capture("102-button-shapes")
        XCTAssertEqual(roomy.cancel - plain.cancel, 16, accuracy: 1)
        XCTAssertEqual(roomy.add - plain.add, 16, accuracy: 1)
    }

    func testTheAddPodcastsGradientFollowsLightAndDark() {
        let app = launch()
        XCTAssertTrue(app.buttons["library-menu"].appears(timeout: 10))
        openFolder("Tech", in: app)
        for mode in ["Light", "Dark"] {
            app.buttons["folder-menu"].tap()
            XCTAssertTrue(app.buttons["Settings"].appears(timeout: 5))
            app.buttons["Settings"].tap()
            XCTAssertTrue(app.buttons["settings-appearance"].appears(timeout: 5))
            app.buttons["settings-appearance"].tap()
            app.segmentedControls.buttons[mode].tap()
            app.closeSettings()
            pickNightSky(in: app)
            let gradient = app.descendants(matching: .any)["add-podcasts-pastel"]
            wait(for: [expectation(for: NSPredicate(format: "value ENDSWITH %@", mode), evaluatedWith: gradient)], timeout: 10)
            capture(mode == "Dark" ? "103-add-podcasts-dark" : "104-add-podcasts-light")
            app.buttons["Cancel"].tap()
            XCTAssertTrue(gradient.disappears(timeout: 5))
        }
    }

    /// Add Podcasts, from a folder, with one podcast picked.
    private func pickNightSky(in app: XCUIApplication) {
        app.buttons["folder-menu"].tap()
        app.buttons["Add Podcasts…"].tap()
        XCTAssertTrue(text("Night Sky", in: app).appears(timeout: 5))
        text("Night Sky", in: app).tap()
        XCTAssertTrue(app.buttons["Add 1"].appears(timeout: 5))
    }

    /// However far a long list scrolls, Add, Cancel and search stay on screen.
    func testAddPodcastsKeepsItsButtonsWhileScrolling() {
        // The largest text makes the demo's few podcasts taller than the screen.
        let app = launch(["-UIPreferredContentSizeCategoryName", "UICTContentSizeCategoryAccessibilityXXXL"])
        XCTAssertTrue(app.buttons["library-menu"].appears(timeout: 10))
        openFolder("Tech", in: app)
        app.buttons["folder-menu"].tap()
        app.buttons["Add Podcasts…"].tap()
        let first = text("Dad Joke Theory", in: app)
        XCTAssertTrue(first.appears(timeout: 5))
        first.tap()
        app.swipeUp()
        app.swipeUp()
        XCTAssertFalse(first.exists && first.isHittable, "the list didn't scroll")
        XCTAssertTrue(app.buttons["Add 1"].isHittable, "Add scrolled away")
        XCTAssertTrue(app.buttons["Cancel"].isHittable, "Cancel scrolled away")
        XCTAssertTrue(app.searchFields["Find a podcast"].isHittable, "search scrolled away")
        capture("100-add-scrolled")
    }

    private func openFolder(_ name: String, in app: XCUIApplication) {
        for _ in 0..<4 where !(text(name, in: app).exists && text(name, in: app).isHittable) { app.swipeUp() }
        text(name, in: app).tap()
        XCTAssertTrue(app.buttons["folder-menu"].appears(timeout: 5))
    }

    /// Dragging is covered by the folder test: folders and unfiled podcasts
    /// share one ForEach and one onMove, and LibraryRowsTests covers how a
    /// drag splits into each kind's order.
    /// One launch, in order: sort, ask and cancel, unsubscribe, file, name, and a folder's own menu.
    func testTheLibrarysPodcastAndFolderActions() {
        let app = launch()

        // Sorting unfiled podcasts.
        XCTAssertTrue(text("Night Sky", in: app).appears(timeout: 10))
        assertOrder(["Slow Cooking", "Trail Miles", "Night Sky"], in: app)
        app.buttons["library-menu"].tap()
        app.buttons["Sort Unfiled A–Z"].tap()
        assertOrder(["Night Sky", "Slow Cooking", "Trail Miles"], in: app)

        // Cancelling an unsubscribe keeps the podcast.
        text("Slow Cooking", in: app).swipeLeft()
        app.buttons["Unsubscribe"].tap()
        XCTAssertTrue(text("Its episodes, downloads and listening history go too.", in: app).appears(timeout: 5))
        XCTAssertTrue(text("Slow Cooking", in: app).exists, "not swept away while asking")
        // iOS anchors the dialog as a popover with no Cancel button; a tap on the empty
        // space below the list dismisses it (one on the status bar does not).
        if app.buttons["Cancel"].exists {
            app.buttons["Cancel"].tap()
        } else {
            // On the title: low down, the tab bar takes the tap and switches tabs.
            app.coordinate(withNormalizedOffset: CGVector(dx: 0.5, dy: 0.1)).tap()
        }
        XCTAssertTrue(waitUntil { !text("Its episodes, downloads and listening history go too.", in: app).exists })
        XCTAssertNotNil(stillOnScreen("Slow Cooking", in: app))

        // Long-pressing a podcast offers its actions; Unsubscribe asks first.
        text("Slow Cooking", in: app).press(forDuration: 1.0)
        XCTAssertTrue(app.buttons["Unsubscribe"].appears(timeout: 5))
        XCTAssertTrue(app.buttons["New Folder…"].exists)
        capture("08-podcast-menu")
        app.buttons["Unsubscribe"].tap()
        XCTAssertTrue(text("Its episodes, downloads and listening history go too.", in: app).appears(timeout: 5),
                      "asks first")
        XCTAssertTrue(text("Slow Cooking", in: app).exists, "not gone until confirmed")
        capture("30-unsubscribe")
        app.buttons["Unsubscribe"].tap()
        XCTAssertTrue(text("Night Sky", in: app).appears(timeout: 5))
        XCTAssertFalse(text("Slow Cooking", in: app).exists)

        // The long-press menu files a podcast in one tap.
        text("Trail Miles", in: app).press(forDuration: 1.0)
        XCTAssertTrue(app.buttons["Tech"].appears(timeout: 5), "folders are in the menu itself")
        app.buttons["Tech"].tap()
        XCTAssertTrue(text("Trail Miles", in: app).disappears(timeout: 5), "filed podcasts leave the unfiled list")

        // A taken folder name can't be saved.
        app.buttons["library-menu"].tap()
        app.buttons["New Folder"].tap()
        let alert = app.alerts["New Folder"]
        XCTAssertTrue(alert.appears(timeout: 5))
        alert.textFields.firstMatch.typeText("news")
        // The alert re-renders after the keystrokes land: wait for Save to follow the name.
        let save = alert.buttons["Save"]
        XCTAssertTrue(waitUntil { !save.isEnabled }, "a taken name can be saved")
        capture("06-name-taken")
        alert.textFields.firstMatch.typeText(" 2")
        XCTAssertTrue(waitUntil { save.isEnabled }, "a free name can't be saved")
        alert.buttons["Save"].tap()
        XCTAssertTrue(text("news 2", in: app).appears(timeout: 5))

        // Long-pressing a folder offers its actions.
        text("News", in: app).press(forDuration: 1.0)
        XCTAssertTrue(app.buttons["Rename"].appears(timeout: 5))
        XCTAssertTrue(app.buttons["Delete Folder"].exists)
        app.buttons["Delete Folder"].tap()
        XCTAssertTrue(text("Its podcasts stay in your library, unfiled.", in: app).appears(timeout: 5))
    }




    /// A long-press menu holds still while it is open: scrolled down its
    /// folders, it stays there, in a list or a grid, over a photo or a moving
    /// background.
    func testAScrolledLongPressMenuStaysScrolled() {
        let app = launch(["-demoFolders", "12", "-artworkDelay"])
        openNews(app)
        assertScrolledMenuHolds(app)
    }

    func testAScrolledGridMenuStaysScrolled() {
        let app = launch(["-demoFolders", "12", "-artworkDelay"])
        XCTAssertTrue(app.buttons["library-menu"].appears(timeout: 10))
        app.buttons["library-menu"].tap()
        app.buttons["View as Grid"].tap()
        openNews(app)
        assertScrolledMenuHolds(app)
    }

    /// A phone redraws the shelf as covers load and episodes download; an open
    /// menu stays put through it.
    func testAScrolledGridMenuStaysScrolledWhileTheShelfRedraws() {
        let app = launch(["-demoFolders", "12", "-demoRedraw"])
        XCTAssertTrue(app.buttons["library-menu"].appears(timeout: 10))
        app.buttons["library-menu"].tap()
        app.buttons["View as Grid"].tap()
        assertScrolledMenuHolds(app, on: "Slow Cooking")
    }

    /// The mini-player ticks once a second while an episode is loaded, playing or not.
    func testAScrolledGridMenuStaysScrolledUnderTheMiniPlayer() {
        let app = launch(["-demoFolders", "12", "-artworkDelay"])
        XCTAssertTrue(app.buttons["library-menu"].appears(timeout: 10))
        app.buttons["library-menu"].tap()
        app.buttons["View as Grid"].tap()
        for _ in 0..<4 where stillOnScreen("Night Sky", in: app) == nil { app.swipeUp() }
        guard let show = stillOnScreen("Night Sky", in: app) else { return XCTFail("no Night Sky on screen") }
        show.tap()
        let play = app.buttons.matching(NSPredicate(format: "label BEGINSWITH %@", "Play Episode 6")).firstMatch
        XCTAssertTrue(play.appears(timeout: 5))
        play.tap()
        XCTAssertTrue(app.staticTexts["mini-player-title"].appears(timeout: 5))
        app.buttons["Pause"].firstMatch.tap()
        app.navigationBars.buttons.element(boundBy: 0).tap()
        assertScrolledMenuHolds(app, on: "Slow Cooking")
    }

    func testAScrolledMenuStaysScrolledInTheLibrary() {
        let app = launch(["-demoFolders", "12", "-artworkDelay"])
        assertScrolledMenuHolds(app, on: "Slow Cooking")
    }

    private func openNews(_ app: XCUIApplication) {
        XCTAssertTrue(text("News", in: app).appears(timeout: 10))
        text("News", in: app).tap()
        XCTAssertTrue(text("Morning Brief", in: app).appears(timeout: 5))
    }

    /// Long-presses a podcast, scrolls its menu to Unsubscribe, and checks it
    /// is still there once anything slow has landed.
    private func assertScrolledMenuHolds(_ app: XCUIApplication, on podcast: String = "Morning Brief",
                                         test: String = #function, file: StaticString = #filePath, line: UInt = #line) {
        let rows = app.buttons.matching(NSPredicate(format: "label == %@ OR label BEGINSWITH %@", podcast, podcast + ","))
        let onScreen = { self.onScreen(podcast, in: app) }
        let unsubscribe = app.buttons["Unsubscribe"]
        let shelf = app.buttons["Shelf 3"]
        // A menu scrolled out of view of Shelf 3 is still open: only its own items say so.
        let menuOpen = { shelf.exists || app.buttons["Tech"].exists || unsubscribe.exists }
        // A synthesized drag sometimes closes the menu instead; that is setup, not the
        // behavior under test, so it is retried.
        let episode = app.buttons["episode-row"].firstMatch
        for _ in 0..<3 where !unsubscribe.isHittable {
            if !menuOpen() {
                // A missed drag can lift as a tap and open the podcast, whose page
                // lists episodes; come back.
                if episode.exists { app.navigationBars.buttons.firstMatch.tap() }
                // Below a long list of folders, the row is off screen until scrolled to,
                // and a missed drag can scroll it away again.
                _ = waitUntil(timeout: 2) { onScreen() != nil }
                for _ in 0..<4 where onScreen() == nil { app.swipeUp() }
                guard let row = onScreen() else {
                    XCTFail("no \(podcast) on screen: \(rows.debugDescription)", file: file, line: line)
                    return
                }
                row.press(forDuration: 1.0)
                XCTAssertTrue(app.buttons["Tech"].appears(timeout: 5), file: file, line: line)
            }
            guard shelf.exists else { continue }
            // A finger that lifts on a menu item picks it, filing the podcast away;
            // this one lifts beside the menu, level with Tech, so it only scrolls.
            let menu = shelf.frame, screen = app.frame
            let x = menu.minX > screen.maxX - menu.maxX ? menu.minX / 2 : (menu.maxX + screen.maxX) / 2
            let origin = app.coordinate(withNormalizedOffset: .zero)
            shelf.coordinate(withNormalizedOffset: CGVector(dx: 0.5, dy: 0.5))
                .press(forDuration: 0.05,
                       thenDragTo: origin.withOffset(CGVector(dx: x, dy: app.buttons["Tech"].frame.midY)),
                       withVelocity: .fast, thenHoldForDuration: 0)
            XCTAssertTrue(rows.firstMatch.exists || menuOpen(), "the drag picked a folder", file: file, line: line)
        }
        XCTAssertTrue(waitUntil { unsubscribe.isHittable }, "the menu didn't scroll", file: file, line: line)
        _ = XCTWaiter.wait(for: [XCTestExpectation(description: "cover loads")], timeout: 6)
        let after = XCTAttachment(screenshot: XCUIScreen.main.screenshot())
        after.name = "Podcasts-menu-\(test.replacingOccurrences(of: "()", with: ""))"
        after.lifetime = .keepAlways
        add(after)
        XCTAssertTrue(unsubscribe.isHittable, "the menu was rebuilt and jumped back to its top", file: file, line: line)
    }

    /// The long-press menu lists the folders: no submenu, whose first tap iOS can drop
    /// while the menu is still appearing.

    /// A swipe asks, like the menu; the row isn't swept away before the answer.


    /// Long-press `element`, then drag it into `target`'s slot, until
    /// `moved`. The drop lands past the target's midpoint in the direction of
    /// travel, as a hand would; its exact center is where the rows trade.
    /// A synthesized press sometimes neither lifts the row nor opens its
    /// menu, and sometimes opens the menu instead (#1837): each miss is
    /// recorded with a screenshot and the press repeated. A row that can't
    /// be dragged misses every time.
    private func drag(_ element: XCUIElement, onto target: XCUIElement, in app: XCUIApplication,
                      until moved: () -> Bool) {
        XCTAssertTrue(waitUntil { element.isHittable && target.isHittable }, "rows never became hittable")
        for attempt in 1...3 {
            let up = target.frame.midY < element.frame.midY
            let to = target.coordinate(withNormalizedOffset: CGVector(dx: 0.5, dy: up ? 0.2 : 0.8))
            let from = element.coordinate(withNormalizedOffset: CGVector(dx: 0.5, dy: 0.5))
            from.press(forDuration: 1.0, thenDragTo: to, withVelocity: .slow, thenHoldForDuration: 0.5)
            if waitUntil(moved) { return }
            let menu = app.buttons["Unsubscribe"].exists || app.buttons["Delete Folder"].exists
            let miss = XCTAttachment(screenshot: XCUIScreen.main.screenshot())
            miss.name = "Podcasts-9\(attempt)-drag-missed-\(menu ? "menu" : "lift")"
            miss.lifetime = .keepAlways
            add(miss)
            if menu {
                // A tap on the status bar doesn't close it; one below the list does.
                // Above the tab bar, which a tap there would switch away from the list.
            app.coordinate(withNormalizedOffset: CGVector(dx: 0.5, dy: 0.82)).tap()
                XCTAssertTrue(waitUntil { element.isHittable }, "the context menu never closed")
            }
        }
        XCTFail("the row never moved in three drags")
    }

    private func inOrder(_ labels: [String], in app: XCUIApplication) -> Bool {
        let tops = labels.map { text($0, in: app).frame.minY }
        return tops == tops.sorted()
    }

    /// Rows appear top to bottom in this order, within a few seconds: a
    /// dropped row lands after the gesture returns.
    private func assertOrder(_ labels: [String], in app: XCUIApplication, line: UInt = #line) {
        XCTAssertTrue(text(labels[0], in: app).appears(timeout: 5), line: line)
        _ = waitUntil { inOrder(labels, in: app) }
        let tops = labels.map { text($0, in: app).frame.minY }
        XCTAssertEqual(tops, tops.sorted(), "\(labels)", line: line)
    }

    private func waitUntil(timeout: TimeInterval = 5, _ condition: () -> Bool) -> Bool {
        let deadline = Date().addingTimeInterval(timeout)
        while !condition() {
            if Date() > deadline { return false }
            RunLoop.current.run(until: Date().addingTimeInterval(0.25))
        }
        return true
    }

    /// The seeded demo library, animations off.
    private func launch(_ extra: [String] = []) -> XCUIApplication {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo", "-demoList", "-noAnimations"] + extra
        logRedraws(of: app)
        app.launch()
        return app
    }

    /// A row's text, alone or as the start of the row's combined label.
    /// A podcast's button with its middle on screen, clear of the tab bar and the
    /// mini player. Other elements carrying its name may have no point to press,
    /// and asking whether they are hittable fails the test; a button can match
    /// with an empty frame.
    private func onScreen(_ podcast: String, in app: XCUIApplication) -> XCUIElement? {
        let bar = app.tabBars.firstMatch, mini = app.staticTexts["mini-player-title"]
        var bottom = bar.exists ? bar.frame.minY : app.frame.maxY
        // The title sits about 15pt below the capsule's top edge.
        if mini.exists { bottom = min(bottom, mini.frame.minY - 20) }
        return app.buttons.matching(NSPredicate(format: "label == %@ OR label BEGINSWITH %@", podcast, podcast + ","))
            .allElementsBoundByIndex.first {
                !$0.frame.isEmpty && app.frame.contains(CGPoint(x: $0.frame.midX, y: $0.frame.midY)) && $0.frame.midY < bottom
            }
    }

    /// `onScreen` once the list has stopped moving: a swipe coasts on, so a
    /// button seen mid-scroll can have slid under the tab bar by the time it's pressed.
    private func stillOnScreen(_ podcast: String, in app: XCUIApplication) -> XCUIElement? {
        var last: CGRect?
        for _ in 0..<12 {
            let found = onScreen(podcast, in: app)
            if let found, found.frame == last { return found }
            last = found?.frame
            RunLoop.current.run(until: Date().addingTimeInterval(0.25))
        }
        return nil
    }

    private func text(_ label: String, in app: XCUIApplication) -> XCUIElement {
        app.descendants(matching: .any)
            .matching(NSPredicate(format: "label == %@ OR label BEGINSWITH %@", label, label + ","))
            .firstMatch
    }

    private func capture(_ screen: String) {
        _ = XCTWaiter.wait(for: [XCTestExpectation(description: "settle")], timeout: 1)
        let attachment = XCTAttachment(data: XCUIScreen.main.screenshot().pngRepresentation, uniformTypeIdentifier: "public.png")
        attachment.name = "Podcasts-\(screen)"
        attachment.lifetime = .keepAlways
        add(attachment)
    }
}
