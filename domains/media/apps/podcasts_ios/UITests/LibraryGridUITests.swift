import XCTest

/// The library and its folders as cover art. Which podcasts a folder tile
/// shows is in PodcastKitTests.
final class LibraryGridUITests: XCTestCase {
    override func setUpWithError() throws {
        continueAfterFailure = false
    }

    func testTheGridShowsFoldersAndPodcastsAndOpensThem() {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo", "-noAnimations"]
        app.launch()

        XCTAssertTrue(app.buttons["library-menu"].waitForExistence(timeout: 10))
        app.buttons["library-menu"].tap()
        app.buttons["View as Grid"].tap()
        XCTAssertTrue(app.buttons["Night Sky"].waitForExistence(timeout: 5), "podcasts are tiles")
        capture("13-grid")

        app.buttons["News, folder, 3 podcasts"].tap()
        XCTAssertTrue(app.navigationBars["News"].waitForExistence(timeout: 5))
        XCTAssertTrue(app.buttons["Morning Brief"].waitForExistence(timeout: 5), "a folder keeps the grid")
        capture("14-folder-grid")
    }

    /// A folder's covers and name fit inside its tile: the strip just inside the
    /// tile's top edge is bare tile, and the covers start below it.
    func testAFoldersCoversFitInsideItsTile() throws {
        let app = launchGrid()

        let tile = app.buttons["News, folder, 3 podcasts"]
        XCTAssertTrue(tile.waitForExistence(timeout: 5))
        let image = tile.screenshot().image
        XCTAssertGreaterThan(try colouredPixels(in: image, atY: image.size.height * 0.25), 0, "no covers to see")
        XCTAssertEqual(try colouredPixels(in: image, atY: 4), 0, "a cover reaches the tile's top edge")
    }

    /// A cover's long-press menu files it in one tap, as a row's does.
    func testTheLongPressMenuFilesAPodcastInOneTap() {
        let app = launchGrid()

        app.buttons["Night Sky"].press(forDuration: 1.0)
        XCTAssertTrue(app.buttons["Tech"].waitForExistence(timeout: 5), "folders are in the menu itself")
        app.buttons["Tech"].tap()
        XCTAssertTrue(app.buttons["Night Sky"].waitForNonExistence(timeout: 5), "filed podcasts leave the unfiled grid")
        XCTAssertTrue(app.buttons["Tech, folder, 3 podcasts"].exists)
    }

    /// A tile lifted and dragged onto another takes its place, and the list
    /// keeps the new order. A press that doesn't move opens the menu, above.
    func testDraggingATileReordersTheGrid() {
        let app = launchGrid()
        let night = app.buttons["Night Sky"], slow = app.buttons["Slow Cooking"]
        XCTAssertTrue(slow.waitForExistence(timeout: 5))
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
        XCTAssertTrue(rowNight.waitForExistence(timeout: 5))
        XCTAssertLessThan(rowNight.frame.minY, rowSlow.frame.minY, "the list keeps the grid's order")
        capture("33-grid-reordered")
    }

    /// #1887: a podcast held over a folder a moment, then let go, goes in.
    func testDroppingAPodcastOnAFolderFilesIt() {
        let app = launchGrid()
        let night = app.buttons["Night Sky"], news = app.buttons["News, folder, 3 podcasts"]
        XCTAssertTrue(news.waitForExistence(timeout: 5))

        night.press(forDuration: 1.0, thenDragTo: news, withVelocity: .slow, thenHoldForDuration: 1.5)
        XCTAssertTrue(night.waitForNonExistence(timeout: 5), "filed podcasts leave the unfiled grid")
        XCTAssertTrue(app.buttons["News, folder, 4 podcasts"].exists)
        XCTAssertFalse(app.buttons["Unsubscribe"].exists, "the drag, not the menu, won")
    }

    /// A folder tile's long-press menu renames it.
    func testAFolderTilesMenuRenamesIt() {
        let app = launchGrid()

        app.buttons["News, folder, 3 podcasts"].press(forDuration: 1.0)
        XCTAssertTrue(app.buttons["Delete Folder"].waitForExistence(timeout: 5))
        app.buttons["Rename"].tap()
        XCTAssertTrue(app.alerts["Rename Folder"].waitForExistence(timeout: 5))
    }

    /// Visiting a podcast takes every tile off screen and back without moving
    /// one; their menus still open.
    func testAGridMenuOpensAfterVisitingAPodcast() {
        let app = launchGrid()

        app.buttons["Night Sky"].tap()
        XCTAssertTrue(app.navigationBars["Night Sky"].waitForExistence(timeout: 5))
        app.navigationBars.buttons.firstMatch.tap()
        XCTAssertTrue(app.buttons["Night Sky"].waitForExistence(timeout: 5))
        app.buttons["Night Sky"].press(forDuration: 1.0)
        XCTAssertTrue(app.buttons["Unsubscribe"].waitForExistence(timeout: 5))
    }

    private func launchGrid() -> XCUIApplication {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo", "-noAnimations"]
        app.launch()
        XCTAssertTrue(app.buttons["library-menu"].waitForExistence(timeout: 10))
        app.buttons["library-menu"].tap()
        app.buttons["View as Grid"].tap()
        XCTAssertTrue(app.buttons["Night Sky"].waitForExistence(timeout: 5))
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
