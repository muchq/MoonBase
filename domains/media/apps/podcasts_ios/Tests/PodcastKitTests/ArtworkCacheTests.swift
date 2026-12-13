import PodcastKit
import XCTest

final class ArtworkCacheTests: XCTestCase {
    fileprivate let art = URL(string: "https://cdn.example/art.jpg")!

    func testAnImageLoadsOncePerSize() async {
        let loads = Loads()
        let cache = ArtworkCache<String> { await loads.record($0) }

        let first = await cache.image(art, pixels: 132)
        let again = await cache.image(art, pixels: 132)
        XCTAssertEqual(first, "art.jpg@132")
        XCTAssertEqual(again, first)
        let bigger = await cache.image(art, pixels: 840)
        XCTAssertEqual(bigger, "art.jpg@840")
        let count = await loads.count
        XCTAssertEqual(count, 2)
    }

    func testAskersWaitingTogetherShareOneLoad() async {
        let loads = Loads(gated: true)
        let cache = ArtworkCache<String> { await loads.record($0) }

        let a = Task { await cache.image(art, pixels: 132) }
        await loads.waitForStart()
        let b = Task { await cache.image(art, pixels: 132) }
        // Let the second asker join the load before it finishes.
        try? await Task.sleep(nanoseconds: 50_000_000)
        await loads.open()
        let results = [await a.value, await b.value]
        XCTAssertEqual(results, ["art.jpg@132", "art.jpg@132"])
        let count = await loads.count
        XCTAssertEqual(count, 1)
    }

    /// A view that re-renders or scrolls away cancels its task; the image
    /// still arrives for the next one to ask.
    func testAnAskerThatGoesAwayDoesNotCancelTheLoad() async {
        let loads = Loads(gated: true)
        let cache = ArtworkCache<String> { await loads.record($0) }

        let gone = Task { await cache.image(art, pixels: 132) }
        await loads.waitForStart()
        // Let the asker settle into its wait, so the cancel reaches a waiter.
        try? await Task.sleep(nanoseconds: 50_000_000)
        gone.cancel()
        await loads.open()
        _ = await gone.value
        let next = await cache.image(art, pixels: 132)
        XCTAssertEqual(next, "art.jpg@132")
        let count = await loads.count
        XCTAssertEqual(count, 1)
    }

    func testAFailedLoadIsTriedAgain() async {
        let loads = Loads(failures: 1)
        let cache = ArtworkCache<String> { await loads.record($0) }

        let failed = await cache.image(art, pixels: 132)
        XCTAssertNil(failed)
        let retried = await cache.image(art, pixels: 132)
        XCTAssertEqual(retried, "art.jpg@132")
    }
}

extension ArtworkCacheTests {
    /// Covers are kept up to a byte budget; past it, the least recently shown go.
    func testPastItsBudgetTheLeastRecentlyShownImageGoes() async {
        let loads = Loads()
        let cache = ArtworkCache<String>(budget: 2, cost: { _ in 1 }) { await loads.record($0) }
        let a = URL(string: "https://cdn.example/a.jpg")!, b = URL(string: "https://cdn.example/b.jpg")!
        let c = URL(string: "https://cdn.example/c.jpg")!

        _ = await cache.image(a, pixels: 132)
        _ = await cache.image(b, pixels: 132)
        _ = await cache.image(a, pixels: 132) // a is now the more recent
        _ = await cache.image(c, pixels: 132) // over budget: b goes
        let before = await loads.count
        _ = await cache.image(a, pixels: 132)
        _ = await cache.image(c, pixels: 132)
        let kept = await loads.count
        XCTAssertEqual(kept, before, "a and c stayed")
        _ = await cache.image(b, pixels: 132)
        let reloaded = await loads.count
        XCTAssertEqual(reloaded, before + 1, "b was dropped")
    }

    func testAnImageBiggerThanTheBudgetIsShownButNotKept() async {
        let loads = Loads()
        let cache = ArtworkCache<String>(budget: 2, cost: { _ in 3 }) { await loads.record($0) }

        let shown = await cache.image(art, pixels: 132)
        XCTAssertEqual(shown, "art.jpg@132")
        _ = await cache.image(art, pixels: 132)
        let count = await loads.count
        XCTAssertEqual(count, 2)
    }
}

/// A loader that counts, can fail its first loads, and can hold every load
/// until opened. Like URLSession, a cancelled load comes back empty.
private actor Loads {
    private(set) var count = 0
    private var failures: Int
    private var gated: Bool
    private var waiting: [CheckedContinuation<Void, Never>] = []
    private var started: [CheckedContinuation<Void, Never>] = []

    init(gated: Bool = false, failures: Int = 0) {
        self.gated = gated
        self.failures = failures
    }

    func record(_ key: ArtworkCache<String>.Key) async -> String? {
        count += 1
        started.forEach { $0.resume() }
        started = []
        if gated { await withCheckedContinuation { waiting.append($0) } }
        if Task.isCancelled { return nil }
        if failures > 0 {
            failures -= 1
            return nil
        }
        return "\(key.url.lastPathComponent)@\(key.pixels)"
    }

    func waitForStart() async {
        if count > 0 { return }
        await withCheckedContinuation { started.append($0) }
    }

    func open() {
        gated = false
        waiting.forEach { $0.resume() }
        waiting = []
    }
}
