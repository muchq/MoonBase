import XCTest
@testable import PodcastKit

final class ClockTests: XCTestCase {
    func testFormat() {
        XCTAssertEqual(Clock.format(0), "0:00")
        XCTAssertEqual(Clock.format(59.9), "0:59")
        XCTAssertEqual(Clock.format(125), "2:05")
        XCTAssertEqual(Clock.format(3723), "1:02:03")
    }

    func testFormatClampsWhatTheMediaCanReport() {
        XCTAssertEqual(Clock.format(-5), "0:00")
        XCTAssertEqual(Clock.format(.nan), "0:00")
        XCTAssertEqual(Clock.format(.infinity), "0:00")
    }

    func testRemainingIsWholeMinutesRoundedUp() {
        XCTAssertEqual(Clock.remaining(position: 0, duration: 3600), "1 hr left")
        XCTAssertEqual(Clock.remaining(position: 3599, duration: 3600), "1 min left")
        XCTAssertEqual(Clock.remaining(position: 0, duration: 5400), "1 hr 30 min left")
        XCTAssertNil(Clock.remaining(position: 0, duration: nil))
        XCTAssertNil(Clock.remaining(position: 3600, duration: 3600))
    }

    func testProgressIsTheFractionPlayed() {
        XCTAssertEqual(Clock.progress(position: 0, duration: 100), 0)
        XCTAssertEqual(Clock.progress(position: 25, duration: 100), 0.25)
        XCTAssertEqual(Clock.progress(position: 100, duration: 100), 1)
    }

    func testProgressClampsWhatTheMediaCanReport() {
        XCTAssertEqual(Clock.progress(position: 150, duration: 100), 1)
        XCTAssertEqual(Clock.progress(position: -5, duration: 100), 0)
        XCTAssertEqual(Clock.progress(position: 10, duration: nil), 0)
        XCTAssertEqual(Clock.progress(position: 10, duration: 0), 0)
        XCTAssertEqual(Clock.progress(position: .nan, duration: 100), 0)
        XCTAssertEqual(Clock.progress(position: 10, duration: .infinity), 0)
    }

    /// Only an episode you've started and not finished shows how far you got.
    func testListenedIsTheFractionOfAStartedEpisode() {
        XCTAssertEqual(Clock.listened(position: 1980, duration: 3300, isPlayed: false), 0.6)
        XCTAssertNil(Clock.listened(position: 0, duration: 3300, isPlayed: false), "not started")
        XCTAssertNil(Clock.listened(position: 1980, duration: 3300, isPlayed: true), "played")
        XCTAssertNil(Clock.listened(position: 3300, duration: 3300, isPlayed: false), "at the end")
        XCTAssertNil(Clock.listened(position: 1980, duration: nil, isPlayed: false), "no length")
    }

    /// The line an episode shows for where you are in it.
    func testStatusSaysPlayedTimeLeftOrLength() {
        XCTAssertEqual(Clock.status(position: 0, duration: 3300, isPlayed: true), "Played")
        XCTAssertEqual(Clock.status(position: 1980, duration: 3300, isPlayed: false), "22 min left")
        XCTAssertEqual(Clock.status(position: 0, duration: 3300, isPlayed: false), "55:00")
        XCTAssertNil(Clock.status(position: 0, duration: nil, isPlayed: false))
    }
}
