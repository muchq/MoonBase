import XCTest
@testable import WordChains

final class DefinitionLinkTests: XCTestCase {
    private func links(_ text: AttributedString) -> [(shown: String, defines: String?)] {
        text.runs.compactMap { run in
            run.link.map { (String(text[run.range].characters), DefinitionLink.word(in: $0)) }
        }
    }

    func testEachWordInAChainLinksToItsOwnDefinition() {
        let text = DefinitionLink.chain(["cold", "cord", "card"])
        XCTAssertEqual(String(text.characters), "cold → cord → card")
        XCTAssertEqual(links(text).map(\.shown), ["cold", "cord", "card"], "The arrows are not links")
        XCTAssertEqual(links(text).map(\.defines), ["cold", "cord", "card"])
    }

    func testAWordShownInCapitalsIsLookedUpInLowerCase() {
        let text = DefinitionLink.chain(["COLD", "CORD"])
        XCTAssertEqual(links(text).map(\.shown), ["COLD", "CORD"])
        XCTAssertEqual(links(text).map(\.defines), ["cold", "cord"])
    }

    func testAnEmptyChainHasNoLinks() {
        XCTAssertTrue(DefinitionLink.chain([]).characters.isEmpty)
    }

    func testOnlyDefinitionLinksNameAWord() throws {
        XCTAssertEqual(DefinitionLink.word(in: try XCTUnwrap(DefinitionLink.url(for: "cold"))), "cold")
        XCTAssertNil(DefinitionLink.word(in: try XCTUnwrap(URL(string: "https://wordchains.uk/cold"))))
        XCTAssertNil(DefinitionLink.word(in: try XCTUnwrap(URL(string: "\(DefinitionLink.scheme):"))))
    }
}
