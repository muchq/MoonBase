@testable import PodcastKit
import XCTest

/// What the transcribing screen says while speech becomes a transcript.
final class TranscribeProgressTests: XCTestCase {
    func testAKnownFractionIsShownAsAWholePercent() {
        XCTAssertEqual(TranscribeProgress.transcribing(0.429).title, "Transcribing… 42%")
        XCTAssertEqual(TranscribeProgress.preparing(0.3).title, "Downloading speech model… 30%")
    }

    func testAnUnknownFractionIsShownWithoutOne() {
        XCTAssertEqual(TranscribeProgress.transcribing(nil).title, "Transcribing…")
        XCTAssertEqual(TranscribeProgress.preparing(nil).title, "Downloading speech model…")
        XCTAssertNil(TranscribeProgress.transcribing(nil).fraction)
    }

    func testHeardThroughIsTheShareOfTheEpisode() {
        XCTAssertEqual(TranscribeProgress.heard(through: 42, of: 100), .transcribing(0.42))
    }

    func testHeardThroughStaysBetweenNoneAndAll() {
        XCTAssertEqual(TranscribeProgress.heard(through: 130, of: 100), .transcribing(1))
        XCTAssertEqual(TranscribeProgress.heard(through: -3, of: 100), .transcribing(0))
    }

    /// A file whose length can't be read still transcribes, with the spinner.
    func testAnUnknownLengthHasNoFraction() {
        XCTAssertEqual(TranscribeProgress.heard(through: 5, of: 0), .transcribing(nil))
        XCTAssertEqual(TranscribeProgress.heard(through: 5, of: .nan), .transcribing(nil))
        XCTAssertEqual(TranscribeProgress.heard(through: .nan, of: 100), .transcribing(nil))
    }

    func testTheFirstReportIsTaken() {
        XCTAssertEqual(TranscribeProgress.advancing(nil, to: .preparing(0.1)), .preparing(0.1))
    }

    /// Reports can land out of order; the bar never moves backwards.
    func testTheBarNeverMovesBack() {
        XCTAssertEqual(TranscribeProgress.advancing(.transcribing(0.5), to: .transcribing(0.4)), .transcribing(0.5))
        XCTAssertEqual(TranscribeProgress.advancing(.transcribing(0.5), to: .transcribing(0.6)), .transcribing(0.6))
        XCTAssertEqual(TranscribeProgress.advancing(.transcribing(0.5), to: .transcribing(nil)), .transcribing(0.5))
        XCTAssertEqual(TranscribeProgress.advancing(.transcribing(nil), to: .transcribing(0.2)), .transcribing(0.2))
    }

    /// A late model-download report doesn't undo transcribing.
    func testALaterStageWinsAndAnEarlierOneIsIgnored() {
        XCTAssertEqual(TranscribeProgress.advancing(.preparing(0.9), to: .transcribing(0)), .transcribing(0))
        XCTAssertEqual(TranscribeProgress.advancing(.transcribing(0.1), to: .preparing(1)), .transcribing(0.1))
    }
}
