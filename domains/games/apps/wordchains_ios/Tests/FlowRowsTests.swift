import XCTest
@testable import WordChains

final class FlowRowsTests: XCTestCase {
    private func origins(_ sizes: [CGSize], width: CGFloat, spacing: CGFloat = 0) -> [CGPoint] {
        FlowRows.frames(for: sizes, width: width, spacing: spacing).map(\.origin)
    }

    func testItemsThatFitShareARow() {
        let size = CGSize(width: 40, height: 44)
        XCTAssertEqual(origins([size, size], width: 100), [CGPoint(x: 0, y: 0), CGPoint(x: 40, y: 0)])
    }

    func testAnItemThatWouldOverflowStartsTheNextRowBelowTheTallest() {
        let sizes = [CGSize(width: 60, height: 44), CGSize(width: 30, height: 50), CGSize(width: 30, height: 44)]
        XCTAssertEqual(origins(sizes, width: 100), [CGPoint(x: 0, y: 0), CGPoint(x: 60, y: 0), CGPoint(x: 0, y: 50)])
    }

    func testAnItemWiderThanTheRowGetsARowOfItsOwnWithNoEmptyRowBeforeIt() {
        let wide = CGSize(width: 150, height: 44)
        XCTAssertEqual(origins([wide], width: 100), [CGPoint(x: 0, y: 0)])
        XCTAssertEqual(origins([CGSize(width: 40, height: 44), wide], width: 100), [CGPoint(x: 0, y: 0), CGPoint(x: 0, y: 44)])
    }

    func testSpacingSeparatesItemsAndRows() {
        let size = CGSize(width: 40, height: 44)
        XCTAssertEqual(origins([size, size, size], width: 100, spacing: 10),
                       [CGPoint(x: 0, y: 0), CGPoint(x: 50, y: 0), CGPoint(x: 0, y: 54)])
    }

    func testFramesKeepTheirItemsSizes() {
        let sizes = [CGSize(width: 40, height: 44), CGSize(width: 70, height: 50)]
        XCTAssertEqual(FlowRows.frames(for: sizes, width: 100, spacing: 0).map(\.size), sizes)
    }

    func testEachArrowTrailsItsWordSoNoRowStartsWithOne() {
        let links = ChainLinks.of(["cool", "coal", "warm"])
        XCTAssertEqual(links.map(\.word), ["cool", "coal", "warm"])
        XCTAssertEqual(links.map(\.arrow), [true, true, false])
        XCTAssertTrue(ChainLinks.of([]).isEmpty)
    }
}
