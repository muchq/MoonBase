@testable import PodcastKit
import XCTest

@MainActor
final class NowPlayingCoverTests: XCTestCase {
    private let one = URL(string: "https://cdn.example/one.jpg")!
    private let two = URL(string: "https://cdn.example/two.jpg")!
    private var shown = 0

    func testTheCoverLoadsOnceForWhatIsPlaying() async {
        let loads = Gate()
        let cover = NowPlayingCover<String> { await loads.load($0) }
        cover.show(one) { self.shown += 1 }
        cover.show(one) { self.shown += 1 }
        await loads.finish(one, with: "one")
        await cover.settled()
        XCTAssertEqual(cover.image, "one")
        cover.show(one) { self.shown += 1 }
        await cover.settled()
        XCTAssertEqual(loads.started, [one])
        XCTAssertEqual(shown, 1)
    }

    func testACoverThatArrivesAfterTheEpisodeChangedIsDropped() async {
        let loads = Gate()
        let cover = NowPlayingCover<String> { await loads.load($0) }
        cover.show(one) {}
        await loads.waitFor(one)
        cover.show(two) {}
        await loads.finish(one, with: "one")
        await loads.finish(two, with: "two")
        await cover.settled()
        XCTAssertEqual(cover.image, "two")
    }

    func testChangingEpisodeClearsTheOldCoverAtOnce() async {
        let loads = Gate()
        let cover = NowPlayingCover<String> { await loads.load($0) }
        cover.show(one) {}
        await loads.finish(one, with: "one")
        await cover.settled()
        cover.show(two) {}
        XCTAssertNil(cover.image)
        cover.show(nil) {}
        await loads.finish(two, with: "two")
        await cover.settled()
        XCTAssertNil(cover.image)
    }

    func testAFailedLoadIsTriedAgainOnTheNextUpdate() async {
        let loads = Gate()
        let cover = NowPlayingCover<String> { await loads.load($0) }
        cover.show(one) {}
        await loads.finish(one, with: nil)
        await cover.settled()
        XCTAssertNil(cover.image)
        cover.show(one) {}
        await loads.finish(one, with: "one")
        await cover.settled()
        XCTAssertEqual(cover.image, "one")
        XCTAssertEqual(loads.started, [one, one])
    }
}

/// Loads that finish when the test says.
@MainActor
private final class Gate {
    private(set) var started: [URL] = []
    private var waiting: [URL: CheckedContinuation<String?, Never>] = [:]

    func load(_ url: URL) async -> String? {
        started.append(url)
        return await withCheckedContinuation { waiting[url] = $0 }
    }

    func waitFor(_ url: URL) async {
        while waiting[url] == nil { await Task.yield() }
    }

    func finish(_ url: URL, with image: String?) async {
        await waitFor(url)
        waiting.removeValue(forKey: url)?.resume(returning: image)
    }
}
