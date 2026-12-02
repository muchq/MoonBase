import Foundation
import XCTest
@testable import WordChains

final class RaceInvitationTests: XCTestCase {
    func testShareURLRoundTripsToTheSameRoom() throws {
        let invite = try XCTUnwrap(RaceInvitation(roomCode: "ab12cd"))
        XCTAssertEqual(invite.roomCode, "AB12CD")
        XCTAssertEqual(invite.url.absoluteString, "https://wordchains.uk/invite/AB12CD")
        XCTAssertEqual(RaceInvitation(url: invite.url), invite)
        XCTAssertEqual(RaceInvitation(url: URL(string: "https://wordchains.uk/invite/ab12cd?source=message")!), invite)
    }

    func testOnlyRecognizesInvitationURLs() {
        for link in [
            "http://wordchains.uk/invite/ABC123",
            "https://wordchains.uk.example.com/invite/ABC123",
            "https://someone@wordchains.uk/invite/ABC123",
            "https://wordchains.uk:8080/invite/ABC123",
            "https://wordchains.uk/support",
            "https://wordchains.uk/invite/ABCDE",
            "https://wordchains.uk/invite/ABC123/extra",
            "https://wordchains.uk/invite/A%2FBC",
            "https://wordchains.uk/invite/AB-123",
        ] {
            XCTAssertNil(RaceInvitation(url: URL(string: link)!), link)
        }
        XCTAssertNil(RaceInvitation(roomCode: "ﬁ12345"))
    }
}
