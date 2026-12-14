@testable import PodcastKit
import XCTest

final class BackgroundLookTests: XCTestCase {
    private func library() throws -> Library { try Library(database: Database(path: ":memory:")) }

    func testTheLookStartsReadable() throws {
        XCTAssertEqual(try library().backgroundLook(), BackgroundLook(dim: 0.55, blur: 0))
    }

    func testTheChosenLookIsKept() throws {
        let library = try library()
        try library.setBackgroundLook(BackgroundLook(dim: 0.7, blur: 12))
        XCTAssertEqual(try library.backgroundLook(), BackgroundLook(dim: 0.7, blur: 12))
    }

    /// Too little dim and rows stop being readable; too much and there's no background.
    func testDimAndBlurStayInRange() {
        XCTAssertEqual(BackgroundLook(dim: 0, blur: -3), BackgroundLook(dim: BackgroundLook.dims.lowerBound, blur: 0))
        XCTAssertEqual(BackgroundLook(dim: 1, blur: 99), BackgroundLook(dim: BackgroundLook.dims.upperBound, blur: BackgroundLook.blurs.upperBound))
    }

    /// The worst photo is plain white. Even there, at the least dim allowed,
    /// white row text clears WCAG AA for body text.
    func testRowsStayReadableOnAWhitePhotoAtTheLeastDim() {
        XCTAssertGreaterThanOrEqual(BackgroundLook.textContrastOnWhite(dim: BackgroundLook.dims.lowerBound), 4.5)
        XCTAssertGreaterThanOrEqual(BackgroundLook.textContrastOnWhite(dim: BackgroundLook().dim), 4.5)
    }

    func testContrastIsMeasuredTheWCAGWay() {
        XCTAssertEqual(BackgroundLook.textContrastOnWhite(dim: 0), 1, accuracy: 1e-9, "white on white")
        XCTAssertEqual(BackgroundLook.textContrastOnWhite(dim: 1), 21, accuracy: 1e-9, "white on black")
        XCTAssertEqual(BackgroundLook.textContrastOnWhite(dim: 0.5), 3.98, accuracy: 0.01, "mid grey, sRGB 0.5")
    }

    func testAGarbledLookReadsAsTheDefault() throws {
        let library = try library()
        try library.setSetting("background-look", to: "lots")
        XCTAssertEqual(try library.backgroundLook(), BackgroundLook())
    }
}

final class PhotoFramingTests: XCTestCase {
    private func library() throws -> Library { try Library(database: Database(path: ":memory:")) }
    private let screen = (width: 400.0, height: 800.0)
    private let landscape = (width: 3000.0, height: 2000.0)

    func testAPhotoStartsCentredAndUnzoomed() throws {
        XCTAssertEqual(try library().photoFraming(), PhotoFraming())
        let layout = PhotoFraming().layout(image: landscape, in: screen)
        XCTAssertEqual(layout.height, 800, accuracy: 1e-9, "fills the taller side")
        XCTAssertEqual(layout.width, 1200, accuracy: 1e-9)
        XCTAssertEqual(layout.dx, 0, accuracy: 1e-9)
        XCTAssertEqual(layout.dy, 0, accuracy: 1e-9)
    }

    func testTheFramingIsKept() throws {
        let library = try library()
        try library.setPhotoFraming(PhotoFraming(zoom: 2, x: -0.5, y: 1))
        XCTAssertEqual(try library.photoFraming(), PhotoFraming(zoom: 2, x: -0.5, y: 1))
        try library.setSetting("background-photo-framing", to: "nonsense")
        XCTAssertEqual(try library.photoFraming(), PhotoFraming())
    }

    /// However it's framed, no edge of the photo comes inside the screen.
    func testThePhotoAlwaysCoversTheScreen() {
        for zoom in [0.5, 1, 1.7, 4, 9] {
            for x in [-2, -1, -0.3, 0, 1, 2.5] {
                for y in [-1.5, -1, 0, 0.4, 1, 3] {
                    for image in [landscape, (width: 1000.0, height: 3000.0), (width: 400.0, height: 800.0)] {
                        let l = PhotoFraming(zoom: zoom, x: x, y: y).layout(image: image, in: screen)
                        XCTAssertLessThanOrEqual(l.dx - l.width / 2, -screen.width / 2 + 1e-9, "left edge")
                        XCTAssertGreaterThanOrEqual(l.dx + l.width / 2, screen.width / 2 - 1e-9, "right edge")
                        XCTAssertLessThanOrEqual(l.dy - l.height / 2, -screen.height / 2 + 1e-9, "top edge")
                        XCTAssertGreaterThanOrEqual(l.dy + l.height / 2, screen.height / 2 - 1e-9, "bottom edge")
                    }
                }
            }
        }
    }

    func testThePhotoFollowsTheFingerUntilItsEdge() {
        let start = PhotoFraming()
        let moved = start.dragged(by: (dx: 100, dy: 0), image: landscape, in: screen)
        let l = moved.layout(image: landscape, in: screen)
        XCTAssertEqual(l.dx, 100, accuracy: 1e-9, "a 100pt drag moves it 100pt")
        let far = start.dragged(by: (dx: 10_000, dy: -10_000), image: landscape, in: screen)
        let edge = far.layout(image: landscape, in: screen)
        XCTAssertEqual(edge.dx - edge.width / 2, -screen.width / 2, accuracy: 1e-9, "left edge meets the screen's")
        XCTAssertEqual(edge.dy, 0, accuracy: 1e-9, "no slack vertically at zoom 1")
    }

    func testZoomScalesThePhotoPastFilling() {
        let l = PhotoFraming(zoom: 2).layout(image: landscape, in: screen)
        XCTAssertEqual(l.width, 2400, accuracy: 1e-9)
        XCTAssertEqual(l.height, 1600, accuracy: 1e-9)
    }

    func testATallPhotoFollowsTheFingerUpAndDown() {
        let portrait = (width: 1000.0, height: 3000.0)
        let moved = PhotoFraming().dragged(by: (dx: 0, dy: 100), image: portrait, in: screen)
        XCTAssertEqual(moved.layout(image: portrait, in: screen).dy, 100, accuracy: 1e-9)
        let far = PhotoFraming().dragged(by: (dx: 0, dy: -10_000), image: portrait, in: screen).layout(image: portrait, in: screen)
        XCTAssertEqual(far.dy + far.height / 2, screen.height / 2, accuracy: 1e-9, "bottom edge meets the screen's")
    }

    func testZoomStaysBetweenFillingAndFourTimes() {
        XCTAssertEqual(PhotoFraming(zoom: 0.2).zoom, 1)
        XCTAssertEqual(PhotoFraming(zoom: 7).zoom, PhotoFraming.zooms.upperBound)
        XCTAssertEqual(PhotoFraming().zoomed(by: 2).zoom, 2)
    }
}
