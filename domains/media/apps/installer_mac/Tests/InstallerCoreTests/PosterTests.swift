import AppKit
import XCTest

@testable import InstallerCore

final class PosterTests: MacTestCase {
    /// Each plug-in's own <Name>_poster_test checks what is in them.
    func testReadsWhatBuildAppCopies() throws {
        let script = URL(filePath: #filePath).appending(path: "../../../copy-posters").standardized
        try execute(script.path, root.path)

        let posters = Poster.all(in: root)

        let copied = try FileManager.default.contentsOfDirectory(atPath: root.path).filter { $0.hasSuffix(".jpg") }
        XCTAssertEqual(posters.count, copied.count)
        for (name, (_, picture)) in posters { XCTAssertNotNil(NSImage(data: picture), name) }
        XCTAssertEqual(posters["moonquake"]?.poster.about.hasPrefix("A synth for kick drums."), true)
        XCTAssertEqual(posters["moonquake"]?.poster.isDark, true)
        XCTAssertEqual(posters["quokka"]?.poster.isDark, false)
    }

    func testLeavesOutOneItCannotRead() throws {
        let good = """
            {"line": "", "about": "", "ink": "#FF8000", "quiet": "#000000", "accent": "#000000", "onAccent": "#000000"}
            """
        for (name, facts) in [
            ("good", good), ("colour", good.replacing("#FF8000", with: "orange")), ("missing", "{}"), ("bare", good),
        ] {
            try Data(facts.utf8).write(to: root.appending(path: "\(name).json"))
            if name != "bare" { try Data([1]).write(to: root.appending(path: "\(name).jpg")) }
        }

        let posters = Poster.all(in: root)

        XCTAssertEqual(Array(posters.keys), ["good"])
        XCTAssertEqual(posters["good"]?.poster.ink, Poster.Colour(0xFF8000))
        XCTAssertEqual(posters["good"]?.poster.ink.red, 1)
        XCTAssertEqual(posters["good"]?.poster.ink.blue, 0)
        XCTAssertTrue(Poster.all(in: root.appending(path: "nowhere")).isEmpty)
    }
}
