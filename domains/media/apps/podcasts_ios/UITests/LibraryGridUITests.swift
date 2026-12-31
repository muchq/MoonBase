import XCTest

/// The library and its folders as cover art. Which podcasts a folder tile
/// shows is in PodcastKitTests.
final class LibraryGridUITests: XCTestCase {
    override func setUpWithError() throws {
        continueAfterFailure = false
    }

    /// A new user's first screen: the empty grid says what to do.
    func testAnEmptyLibraryOffersSearchAndImport() {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo", "-noAnimations", "-demoEmpty"]
        app.launch()
        XCTAssertTrue(app.staticTexts["No podcasts"].appears(timeout: 10))
        XCTAssertTrue(app.buttons["Import OPML"].isHittable)
        capture("97-first-run")
        app.buttons["Search"].firstMatch.tap()
        // Typing without tapping the field fails unless Search focused it.
        let field = app.searchFields["Search podcasts or add RSS URL"]
        field.typeText("sky")
        // The last letter can land after typeText returns.
        wait(for: [expectation(for: NSPredicate(format: "value == 'sky'"), evaluatedWith: field)], timeout: 10)
    }

    /// One launch, in order: the grid itself, a folder's covers and menu, then filing by menu,
    /// by drop, and a menu after visiting a podcast.
    func testTheGridShowsFilesAndOpens() throws {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo", "-noAnimations"]
        app.launch()

        XCTAssertTrue(app.buttons["library-menu"].appears(timeout: 10))
        XCTAssertTrue(app.buttons["Night Sky"].appears(timeout: 5), "podcasts are tiles")
        capture("13-grid")

        // A folder's covers fit inside its tile.
        let news = app.buttons["News, folder, 3 podcasts"]
        XCTAssertTrue(news.appears(timeout: 5))
        let image = news.screenshot().image
        XCTAssertGreaterThan(try colouredPixels(in: image, atY: image.size.height * 0.25), 0, "no covers to see")
        XCTAssertEqual(try colouredPixels(in: image, atY: 4), 0, "a cover reaches the tile's top edge")

        // A folder opens and keeps the grid.
        news.tap()
        XCTAssertTrue(app.navigationBars["News"].appears(timeout: 5))
        XCTAssertTrue(app.buttons["Morning Brief"].appears(timeout: 5), "a folder keeps the grid")
        capture("14-folder-grid")
        app.navigationBars.buttons.firstMatch.tap()

        // A folder tile's menu renames it.
        XCTAssertTrue(news.appears(timeout: 5))
        news.press(forDuration: 1.0)
        XCTAssertTrue(app.buttons["Delete Folder"].appears(timeout: 5))
        app.buttons["Rename"].tap()
        let rename = app.alerts["Rename Folder"]
        XCTAssertTrue(rename.appears(timeout: 5))
        rename.buttons["Cancel"].tap()

        // The long-press menu files a podcast in one tap.
        let night = app.buttons["Night Sky"]
        XCTAssertTrue(night.appears(timeout: 5))
        night.press(forDuration: 1.0)
        XCTAssertTrue(app.buttons["Tech"].appears(timeout: 5), "folders are in the menu itself")
        app.buttons["Tech"].tap()
        XCTAssertTrue(night.disappears(timeout: 5), "filed podcasts leave the unfiled grid")
        XCTAssertTrue(app.buttons["Tech, folder, 3 podcasts"].exists)

        // Dropping a podcast on a folder files it.
        let slow = app.buttons["Slow Cooking"]
        XCTAssertTrue(slow.appears(timeout: 5))
        slow.press(forDuration: 1.0, thenDragTo: news, withVelocity: .slow, thenHoldForDuration: 1.5)
        XCTAssertTrue(slow.disappears(timeout: 5), "filed podcasts leave the unfiled grid")
        XCTAssertTrue(app.buttons["News, folder, 4 podcasts"].exists)
        XCTAssertFalse(app.buttons["Unsubscribe"].exists, "the drag, not the menu, won")

        // A tile's menu still opens after visiting its podcast.
        let trail = app.buttons["Trail Miles"]
        XCTAssertTrue(trail.appears(timeout: 5))
        trail.tap()
        XCTAssertTrue(app.navigationBars["Trail Miles"].appears(timeout: 5))
        app.navigationBars.buttons.firstMatch.tap()
        XCTAssertTrue(trail.appears(timeout: 5))
        trail.press(forDuration: 1.0)
        XCTAssertTrue(app.buttons["Unsubscribe"].appears(timeout: 5))
    }

    /// A folder's covers and name fit inside its tile: the strip just inside the
    /// tile's top edge is bare tile, and the covers start below it.

    /// A cover's long-press menu files it in one tap, as a row's does.

    /// A tile lifted and dragged onto another takes its place, and the list
    /// keeps the new order. A press that doesn't move opens the menu, above.
    func testDraggingATileReordersTheGrid() {
        let app = launchGrid()
        let night = app.buttons["Night Sky"], slow = app.buttons["Slow Cooking"]
        XCTAssertTrue(slow.appears(timeout: 5))
        XCTAssertLessThan(slow.frame.minX, night.frame.minX)

        // Long enough to lift past the menu's threshold, as the menu tests press.
        night.press(forDuration: 1.0, thenDragTo: slow, withVelocity: .slow, thenHoldForDuration: 0.6)
        let moved = NSPredicate { _, _ in night.exists && slow.exists && night.frame.minX < slow.frame.minX }
        XCTAssertEqual(XCTWaiter.wait(for: [XCTNSPredicateExpectation(predicate: moved, object: nil)], timeout: 5), .completed,
                       "Night Sky took Slow Cooking's place")
        XCTAssertFalse(app.buttons["Unsubscribe"].exists, "the drag, not the menu, won")

        app.buttons["library-menu"].tap()
        app.buttons["View as List"].tap()
        let rowNight = app.buttons.matching(NSPredicate(format: "label BEGINSWITH %@", "Night Sky")).firstMatch
        let rowSlow = app.buttons.matching(NSPredicate(format: "label BEGINSWITH %@", "Slow Cooking")).firstMatch
        XCTAssertTrue(rowNight.appears(timeout: 5))
        XCTAssertLessThan(rowNight.frame.minY, rowSlow.frame.minY, "the list keeps the grid's order")
        capture("33-grid-reordered")

        app.buttons["library-menu"].tap()
        app.buttons["View as Grid"].tap()
        XCTAssertTrue(app.buttons["News, folder, 3 podcasts"].appears(timeout: 5), "back to tiles")
    }

    /// #1887: a podcast held over a folder a moment, then let go, goes in.

    /// A folder tile's long-press menu renames it.

    /// Visiting a podcast takes every tile off screen and back without moving
    /// one; their menus still open.

    private func launchGrid() -> XCUIApplication {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo", "-noAnimations"]
        app.launch()
        XCTAssertTrue(app.buttons["library-menu"].appears(timeout: 10))
        XCTAssertTrue(app.buttons["Night Sky"].appears(timeout: 5))
        return app
    }

    /// Pixels on one row, clear of the rounded corners, that are colour rather than grey.
    private func colouredPixels(in image: UIImage, atY y: CGFloat) throws -> Int {
        let cg = try XCTUnwrap(image.cgImage)
        let (width, height) = (cg.width, cg.height)
        var bytes = [UInt8](repeating: 0, count: width * height * 4)
        try bytes.withUnsafeMutableBytes { buffer in
            let context = try XCTUnwrap(CGContext(
                data: buffer.baseAddress, width: width, height: height, bitsPerComponent: 8, bytesPerRow: width * 4,
                space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue))
            context.draw(cg, in: CGRect(x: 0, y: 0, width: width, height: height))
        }
        let scale = CGFloat(width) / image.size.width
        let row = Int(y * scale)
        let inset = Int(16 * scale)
        return (inset..<(width - inset)).filter { x in
            let i = (row * width + x) * 4
            let channels = bytes[i..<i + 3].map(Int.init)
            return channels.max()! - channels.min()! > 40
        }.count
    }

    private func capture(_ screen: String) {
        _ = XCTWaiter.wait(for: [XCTestExpectation(description: "settle")], timeout: 1)
        let attachment = XCTAttachment(data: XCUIScreen.main.screenshot().pngRepresentation, uniformTypeIdentifier: "public.png")
        attachment.name = "Podcasts-\(screen)"
        attachment.lifetime = .keepAlways
        add(attachment)
    }
}
