@testable import PodcastKit
import XCTest

final class BackgroundTests: XCTestCase {
    private func library() throws -> Library { try Library(database: Database(path: ":memory:")) }

    func testTheBackgroundIsNoneUntilChosen() throws {
        XCTAssertEqual(try library().background(), Background.none)
    }

    func testTheChosenBackgroundIsKept() throws {
        let library = try library()
        // Ends on None, so clearing a choice is covered too.
        for choice in Background.allCases.reversed() {
            try library.setBackground(choice)
            XCTAssertEqual(try library.background(), choice)
        }
    }

    func testAnUnknownStoredBackgroundReadsAsNone() throws {
        let library = try library()
        try library.setSetting("background", to: "lava-lamp")
        XCTAssertEqual(try library.background(), Background.none)
    }

    func testUpgradePreservesEachBackgroundAndItsAppearance() throws {
        for (raw, scene, mode) in [("lightLandscape", Background.landscape, AppAppearance.light),
                                  ("landscape", .landscape, .dark), ("fractal", .fractal, .dark),
                                  ("photo", .photo, .dark), ("space", .space, .dark)] {
            let db = try Database(path: ":memory:")
            try db.migrate(Array(Library.migrations.dropLast()))
            try db.run("INSERT INTO setting(key, value) VALUES ('background', ?)", [.text(raw)])
            let library = try Library(database: db)
            XCTAssertEqual(try library.background(), scene)
            XCTAssertEqual(try library.appearance(), mode)
            try library.setAppearance(.system)
            XCTAssertEqual(try Library(database: db).appearance(), .system)
        }
    }

    func testAppearanceAndBackgroundAreIndependent() throws {
        let db = try Database(path: ":memory:")
        let library = try Library(database: db)
        XCTAssertEqual(try library.appearance(), .system)
        for mode in AppAppearance.allCases {
            try library.setAppearance(mode)
            for scene in Background.allCases {
                try library.setBackground(scene)
                XCTAssertEqual(try Library(database: db).appearance(), mode)
            }
        }
        try library.setSetting("appearance", to: "unknown")
        XCTAssertEqual(try library.appearance(), .system)
        XCTAssertGreaterThanOrEqual(BackgroundLook.textContrastOnBlack(fade: BackgroundLook.dims.lowerBound), 4.5)
    }

    func testOnlyTheGeneratedBackgroundsAnimate() {
        XCTAssertEqual(Background.allCases.filter(\.isAnimated), [.fractal, .landscape, .space])
    }

    func testAnimationRunsOnlyWhenSeenOnFullPowerWithMotionWelcome() {
        XCTAssertFalse(Background.isStill(seen: true, lowPower: false, reduceMotion: false))
        XCTAssertTrue(Background.isStill(seen: false, lowPower: false, reduceMotion: false))
        XCTAssertTrue(Background.isStill(seen: true, lowPower: true, reduceMotion: false))
        XCTAssertTrue(Background.isStill(seen: true, lowPower: false, reduceMotion: true))
    }

    /// The app in front with nothing over the library: no sheet, no pushed screen.
    func testTheLibraryIsSeenOnlyWhenNothingCoversIt() {
        XCTAssertTrue(Background.isSeen(active: true, onScreen: true, sheets: 0))
        XCTAssertFalse(Background.isSeen(active: false, onScreen: true, sheets: 0))
        XCTAssertFalse(Background.isSeen(active: true, onScreen: false, sheets: 0))
        XCTAssertFalse(Background.isSeen(active: true, onScreen: true, sheets: 1))
    }

    // MARK: photo

    private func photo() throws -> BackgroundPhoto {
        let directory = FileManager.default.temporaryDirectory.appending(path: "bg-\(UUID())")
        addTeardownBlock { try? FileManager.default.removeItem(at: directory) }
        return BackgroundPhoto(directory: directory)
    }

    func testAPhotoIsKeptAsTheAppsOwnCopy() throws {
        let photo = try photo()
        XCTAssertNil(photo.load())
        XCTAssertFalse(photo.exists)
        try photo.save(Data([1, 2, 3]))
        XCTAssertTrue(photo.exists)
        XCTAssertEqual(photo.load(), Data([1, 2, 3]))
        try photo.save(Data([4]))
        XCTAssertEqual(photo.load(), Data([4]))
    }
}

final class BackgroundArtTests: XCTestCase {
    // MARK: fractal

    func testTheJuliaParameterDriftsSlowlyAndReturns() {
        let start = Julia.parameter(at: 0)
        let soon = Julia.parameter(at: 1)
        XCTAssertLessThan(hypot(soon.re - start.re, soon.im - start.im), 0.02)
        let back = Julia.parameter(at: Julia.period)
        XCTAssertEqual(back.re, start.re, accuracy: 1e-9)
        XCTAssertEqual(back.im, start.im, accuracy: 1e-9)
    }

    func testDaylightChangesTheFractalPalette() {
        let c = Julia.parameter(at: 40)
        let light = Julia.render(width: 8, height: 6, c: c, daylight: true)
        XCTAssertEqual(light.count, 8 * 6 * 4)
        XCTAssertNotEqual(light, Julia.render(width: 8, height: 6, c: c))
    }

    func testAJuliaFrameHasOnePixelPerPoint() {
        let frame = Julia.render(width: 8, height: 6, c: Julia.parameter(at: 0))
        XCTAssertEqual(frame.count, 8 * 6 * 4)
        XCTAssertTrue(stride(from: 3, to: frame.count, by: 4).allSatisfy { frame[$0] == 255 }, "opaque")
    }

    /// Julia sets are symmetric through the origin, so the frame is symmetric through its centre.
    func testAJuliaFrameIsSymmetricThroughItsCentre() {
        let (w, h) = (24, 18)
        let frame = Julia.render(width: w, height: h, c: Julia.parameter(at: 40))
        for y in 0..<h {
            for x in 0..<w {
                let a = (y * w + x) * 4, b = ((h - 1 - y) * w + (w - 1 - x)) * 4
                XCTAssertEqual(Array(frame[a..<a + 4]), Array(frame[b..<b + 4]), "(\(x), \(y))")
            }
        }
    }

    /// Escape time counted smoothly, so colour bands blend instead of stepping.
    func testJuliaEscapeTimeIsContinuousOutsideTheSet() {
        let c = Julia.parameter(at: 0)
        var last = Julia.escape(re: -3, im: 0, c: c, iterations: 48)
        for step in 1...6_000 {
            let x = -3 + Double(step) * 0.001
            let next = Julia.escape(re: x, im: 0, c: c, iterations: 48)
            XCTAssertLessThan(abs(next - last), 0.05, "at \(x)")
            last = next
        }
    }

    func testPointsThatNeverEscapeCountEveryIteration() {
        XCTAssertEqual(Julia.escape(re: 0, im: 0, c: (0, 0), iterations: 48), 48)
    }

    func testAJuliaFrameIsNotOneFlatColour() {
        let frame = Julia.render(width: 32, height: 32, c: Julia.parameter(at: 0))
        let colours = Set(stride(from: 0, to: frame.count, by: 4).map { Array(frame[$0..<$0 + 3]) })
        XCTAssertGreaterThan(colours.count, 8)
    }

    // MARK: landscape

    func testRidgesStayInRangeAndRiseSmoothly() {
        var last = Ridge.height(at: 0, seed: 1)
        for step in 1...2_000 {
            let x = Double(step) * 0.01
            let h = Ridge.height(at: x, seed: 1)
            XCTAssertTrue((0...1).contains(h), "\(h) at \(x)")
            XCTAssertLessThan(abs(h - last), 0.05, "jump at \(x)")
            last = h
        }
    }

    /// No creases: the slope changes gently everywhere, so ridges read as hills, not zigzags.
    func testRidgesHaveNoCreases() {
        let d = 0.001
        for step in 1..<4_000 {
            let x = Double(step) * 0.0025
            let bend = Ridge.height(at: x + d, seed: 4) - 2 * Ridge.height(at: x, seed: 4) + Ridge.height(at: x - d, seed: 4)
            XCTAssertLessThan(abs(bend), 1e-4, "crease at \(x)")
        }
    }

    func testEachRidgeHasItsOwnShape() {
        XCTAssertEqual(Ridge.height(at: 3.3, seed: 2), Ridge.height(at: 3.3, seed: 2))
        XCTAssertNotEqual(Ridge.height(at: 3.3, seed: 2), Ridge.height(at: 3.3, seed: 3))
    }

    // MARK: space

    func testMoonPassesInFrontOfAndBehindThePlanet() {
        let period = SpaceMoon.period
        let start = SpaceMoon.position(at: 0)
        XCTAssertGreaterThan(start.x, 2.22, "Outside the outer ring")
        let near = SpaceMoon.position(at: period / 4)
        let far = SpaceMoon.position(at: 3 * period / 4)
        XCTAssertTrue(near.inFront)
        XCTAssertFalse(far.inFront)
        XCTAssertLessThan(hypot(near.x, near.y) + 0.16, 1)
        XCTAssertEqual(near.y, -far.y, accuracy: 1e-9)
        let end = SpaceMoon.position(at: period)
        XCTAssertEqual(start.x, end.x, accuracy: 1e-9)
        XCTAssertEqual(start.y, end.y, accuracy: 1e-9)
    }

    func testTheStarFieldIsTheSameEveryLaunch() {
        XCTAssertEqual(StarField.stars(count: 50, seed: 7), StarField.stars(count: 50, seed: 7))
        XCTAssertEqual(StarField.stars(count: 50, seed: 7).count, 50)
    }

    func testStarsTurnAboutTheCentreWithoutDrifting() {
        for star in StarField.stars(count: 50, seed: 7) {
            let start = star.position(at: 0), later = star.position(at: 90)
            XCTAssertLessThanOrEqual(star.radius, 0.5.squareRoot())
            XCTAssertEqual(hypot(start.x - 0.5, start.y - 0.5), hypot(later.x - 0.5, later.y - 0.5), accuracy: 1e-9)
            let turned = atan2(later.y - 0.5, later.x - 0.5) - atan2(start.y - 0.5, start.x - 0.5)
            let expected = 2 * Double.pi * 90 / StarField.Star.turn
            XCTAssertEqual(cos(turned), cos(expected), accuracy: 1e-9)
            XCTAssertEqual(sin(turned), sin(expected), accuracy: 1e-9)
        }
    }
}
