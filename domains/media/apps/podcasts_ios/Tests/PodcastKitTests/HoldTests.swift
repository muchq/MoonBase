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

    /// A menu that opens while the last one is still closing holds its own actions.
    func testAHoldBegunTwiceWaitsForBothEnds() async {
        let hold = Hold()
        var ran = false
        hold.begin()
        hold.begin()
        hold.end()
        hold.run { ran = true }
        XCTAssertFalse(ran)
        hold.end()
        XCTAssertTrue(ran)
    }

    func testAnActionRunByAHeldActionRunsInTheSameEnd() async {
        let hold = Hold()
        var ran = false
        hold.begin()
        hold.run { hold.run { ran = true } }
        hold.end()
        XCTAssertTrue(ran)
    }

    /// A menu torn down without closing must not hold every later action.
    func testReleasingRunsWhatIsHeldAndHoldsNothingMore() async {
        let hold = Hold()
        var ran: [Int] = []
        hold.begin()
        hold.begin()
        hold.run { ran.append(1) }
        hold.release()
        XCTAssertEqual(ran, [1])
        hold.run { ran.append(2) }
        XCTAssertEqual(ran, [1, 2])
    }
}
