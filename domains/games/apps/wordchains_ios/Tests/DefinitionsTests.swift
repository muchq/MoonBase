import XCTest
@testable import WordChains

// A chain word's definition comes from WordNet, bundled as definitions.json by
// //domains/games/libs/wordnet; a word WordNet lacks gets a quip instead.
final class DefinitionsTests: XCTestCase {

    private let json = Data("""
    {"coal": ["noun", "fossil fuel"], "ran": ["verb", "move fast", "run"]}
    """.utf8)

    private func entries() throws -> [String: Definitions.Entry] {
        try XCTUnwrap(Definitions.parse(json))
    }

    // MARK: - Reading the bundled file

    func testAnEntryIsItsPartOfSpeechAndGloss() throws {
        XCTAssertEqual(try entries()["coal"], Definitions.Entry(partOfSpeech: "noun", gloss: "fossil fuel", base: nil))
    }

    func testAnInflectionNamesTheWordItIsDefinedThrough() throws {
        XCTAssertEqual(try entries()["ran"]?.base, "run")
    }

    func testARowWithoutAGlossIsSkipped() throws {
        let entries = try XCTUnwrap(Definitions.parse(Data(#"{"coal": ["noun"], "ran": ["verb", "move fast"]}"#.utf8)))
        XCTAssertEqual(Array(entries.keys), ["ran"])
    }

    func testMalformedJSONHasNoEntries() {
        XCTAssertNil(Definitions.parse(Data("[".utf8)))
    }

    // BUILD bundles the file by this name; a rename on either side would ship
    // it and leave every word on a quip.
    func testTheFileIsLookedUpAsDefinitionsJson() {
        XCTAssertEqual(Definitions.fileName, "definitions.json")
    }

    func testTheFileIsReadFromTheBundleItShipsIn() throws {
        let dir = FileManager.default.temporaryDirectory.appendingPathComponent("definitions-\(UUID())")
        try FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
        defer { try? FileManager.default.removeItem(at: dir) }
        try json.write(to: dir.appendingPathComponent(Definitions.fileName))
        XCTAssertEqual(Definitions.load(from: try XCTUnwrap(Bundle(url: dir)))?["coal"]?.gloss, "fossil fuel")
    }

    // MARK: - What a tap shows

    func testAKnownWordShowsItsGlossWhateverItsCase() throws {
        let card = Definitions.card(for: "COAL", in: try entries(), quip: { "unused" })
        XCTAssertEqual(card, Definitions.Card(word: "coal", note: "noun", text: "fossil fuel", known: true))
    }

    func testAnInflectionSaysWhichWordIsDefined() throws {
        let card = Definitions.card(for: "ran", in: try entries(), quip: { "unused" })
        XCTAssertEqual(card.note, "verb · form of run")
        XCTAssertEqual(card.text, "move fast")
    }

    func testAnUnknownWordGetsAQuip() throws {
        let card = Definitions.card(for: "zax", in: try entries(), quip: { "a quip" })
        XCTAssertEqual(card, Definitions.Card(word: "zax", note: nil, text: "a quip", known: false))
    }

    func testAQuipIsDrawnAtRandomFromTheList() {
        var rng = Counter(steps: Definitions.quips.count)
        let drawn = (0..<Definitions.quips.count).map { _ in Definitions.quip(using: &rng) }
        XCTAssertEqual(Set(drawn), Set(Definitions.quips))
    }

    func testThereIsMoreThanOneQuip() {
        XCTAssertGreaterThan(Set(Definitions.quips).count, 1)
    }
}

/// Walks the generator's range in even steps, so `steps` draws of
/// randomElement visit each of `steps` elements once.
private struct Counter: RandomNumberGenerator {
    private let step: UInt64
    private var n: UInt64 = 0
    init(steps: Int) { step = UInt64.max / UInt64(max(steps, 1)) + 1 }
    mutating func next() -> UInt64 {
        defer { n &+= step }
        return n
    }
}
