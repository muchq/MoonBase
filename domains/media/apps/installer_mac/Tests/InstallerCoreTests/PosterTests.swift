import Foundation
import ImageIO
import XCTest

@testable import InstallerCore

final class PosterTests: MacTestCase {
    /// With what build-app copies.
    func testEveryReleasedPluginHasOne() throws {
        let script = URL(filePath: #filePath).appending(path: "../../../copy-posters").standardized
        try execute(script.path, root.path)

        let posters = Poster.all(in: root)

        XCTAssertEqual(posters.keys.sorted(), ["billionaire", "moono", "moonquake", "polymoon", "quokka", "trucks"])
        for (name, (poster, picture)) in posters {
            XCTAssertFalse(poster.line.isEmpty, name)
            let source = try XCTUnwrap(CGImageSourceCreateWithData(picture as CFData, nil), name)
            let image = try XCTUnwrap(CGImageSourceCreateImageAtIndex(source, 0, nil), name)
            XCTAssertEqual([image.width, image.height], [1760, 1120], name)
        }
        XCTAssertEqual(posters["moonquake"]?.poster.isDark, true)
        XCTAssertEqual(posters["quokka"]?.poster.isDark, false)
    }

    func testLeavesOutOneItCannotRead() throws {
        let good = """
            {"line": "", "ink": "#FF8000", "quiet": "#000000", "accent": "#000000", "onAccent": "#000000"}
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
