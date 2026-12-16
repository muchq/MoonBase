import XCTest
@testable import PodcastKit

@MainActor
final class HoldTests: XCTestCase {
    func testAnActionRunsAtOnceWhenNothingHoldsIt() async {
        let hold = Hold()
        var ran = false
        hold.run { ran = true }
        XCTAssertTrue(ran)
    }

    func testAHeldActionWaitsForTheHoldToEnd() async {
        let hold = Hold()
        var ran: [Int] = []
        hold.begin()
        hold.run { ran.append(1) }
        hold.run { ran.append(2) }
        XCTAssertEqual(ran, [])
        hold.end()
        XCTAssertEqual(ran, [1, 2])
    }

    func testAnEndedHoldRunsEachActionOnce() async {
        let hold = Hold()
        var runs = 0
        hold.begin()
        hold.run { runs += 1 }
        hold.end()
        hold.end()
        XCTAssertEqual(runs, 1)
        hold.run { runs += 1 }
        XCTAssertEqual(runs, 2)
    }
}
