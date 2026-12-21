@testable import PodcastKit
import XCTest

/// Settings' "Transcribe downloads": which downloads qualify, and the queue
/// that transcribes them one at a time.
@MainActor
final class AutoTranscribeTests: XCTestCase {
    private var library: Library!
    private var podcast: Int64!
    private var transcripts: Transcripts!
    private let now = Date(timeIntervalSince1970: 1_800_000_000)

    override func setUp() async throws {
        library = try Library(database: Database(path: ":memory:"))
        podcast = try library.addPodcast(feedURL: URL(string: "https://x.test/feed.xml")!, title: "Show")
        transcripts = Transcripts(library: library, client: FakeHTTP())
        try library.setAutoTranscribesDownloads(true)
    }

    /// Downloaded unless `downloaded` is false.
    private func episode(_ guid: String, links: [TranscriptLink] = [], downloaded: Bool = true, cache: Bool = false) throws -> Episode {
        let parsed = ParsedEpisode(guid: guid, title: guid, summary: nil, audioURL: URL(string: "https://x.test/\(guid).mp3")!,
                                   audioType: nil, audioLength: nil, duration: nil, publishedAt: now, artworkURL: nil,
                                   transcripts: links)
        try library.apply(ParsedFeed(title: "Show", author: nil, episodes: [parsed]), to: podcast, validators: Validators(), at: now)
        let id = try library.episodes(podcastID: podcast).first { $0.guid == guid }!.id
        if downloaded {
            try library.requestDownload(episodeID: id, cache: cache)
            try library.recordDownload(episodeID: id, file: "\(id).mp3", bytes: 1, at: now)
        }
        return try library.episode(id: id)!
    }

    private func file(_ episode: Episode) -> URL { URL(fileURLWithPath: "/downloads/\(episode.id).mp3") }

    // MARK: which downloads

    func testADownloadWithNoTranscriptQualifies() async throws {
        XCTAssertTrue(try transcripts.wantsAutoTranscription(episodeID: try episode("a").id))
    }

    func testNothingQualifiesWithTheSettingOff() async throws {
        let a = try episode("a")
        try library.setAutoTranscribesDownloads(false)
        XCTAssertFalse(try transcripts.wantsAutoTranscription(episodeID: a.id))
        XCTAssertFalse(try library.autoTranscribesDownloads(), "off by default once cleared")
    }

    func testThePublishersTranscriptIsFetchedInstead() async throws {
        let link = TranscriptLink(url: URL(string: "https://x.test/a.vtt")!, type: "text/vtt", language: nil)
        XCTAssertFalse(try transcripts.wantsAutoTranscription(episodeID: try episode("a", links: [link]).id))
    }

    func testAnEpisodeAlreadyTranscribedIsLeftAlone() async throws {
        let a = try episode("a")
        try library.saveTranscript([Cue(start: 0, end: 1, text: "done")], episodeID: a.id, source: .onDevice)
        XCTAssertFalse(try transcripts.wantsAutoTranscription(episodeID: a.id))
    }

    func testOnlyTheUsersOwnDownloadsQualify() async throws {
        XCTAssertFalse(try transcripts.wantsAutoTranscription(episodeID: try episode("a", downloaded: false).id), "not landed")
        XCTAssertFalse(try transcripts.wantsAutoTranscription(episodeID: try episode("b", cache: true).id),
                       "cached only because it played")
    }

    func testAShowCanTurnItOnWithTheSettingOff() async throws {
        let a = try episode("a")
        try library.setAutoTranscribesDownloads(false)
        try library.setAutoTranscribes(true, podcastID: podcast)
        XCTAssertEqual(try library.podcast(id: podcast)?.autoTranscribes, true)
        XCTAssertTrue(try transcripts.wantsAutoTranscription(episodeID: a.id))
    }

    func testAShowCanTurnItOffWithTheSettingOn() async throws {
        let a = try episode("a")
        try library.setAutoTranscribes(false, podcastID: podcast)
        XCTAssertFalse(try transcripts.wantsAutoTranscription(episodeID: a.id))
    }

    func testAShowWithNoChoiceFollowsTheSetting() async throws {
        let a = try episode("a")
        try library.setAutoTranscribes(true, podcastID: podcast)
        try library.setAutoTranscribes(nil, podcastID: podcast)
        XCTAssertNil(try library.podcast(id: podcast)?.autoTranscribes)
        XCTAssertTrue(try transcripts.wantsAutoTranscription(episodeID: a.id))
        try library.setAutoTranscribesDownloads(false)
        XCTAssertFalse(try transcripts.wantsAutoTranscription(episodeID: a.id))
    }

    // MARK: the queue

    private func transcriptions(_ transcriber: GatedTranscriber) -> Transcriptions {
        Transcriptions(transcripts: transcripts, transcriber: transcriber)
    }

    private func settle(until done: () throws -> Bool) async rethrows {
        for _ in 0..<2000 where try !done() { try? await Task.sleep(for: .milliseconds(1)) }
    }

    func testQueuedDownloadsAreTranscribedOneAtATime() async throws {
        let a = try episode("a"), b = try episode("b")
        let transcriber = GatedTranscriber()
        let queue = transcriptions(transcriber)
        queue.enqueue(a, file: file(a))
        queue.enqueue(b, file: file(b))
        await settle { queue.progress[a.id] != nil }
        XCTAssertTrue(queue.isRunning(a.id))
        XCTAssertFalse(queue.isRunning(b.id), "b waits for a")
        XCTAssertEqual(transcriber.calls, 1)
        transcriber.open()
        try await settle { try library.transcriptSource(episodeID: b.id) != nil }
        XCTAssertEqual(try library.transcriptSource(episodeID: a.id), .onDevice)
        XCTAssertEqual(try library.transcriptSource(episodeID: b.id), .onDevice)
        XCTAssertEqual(transcriber.calls, 2)
    }

    func testAnEpisodeQueuedTwiceIsTranscribedOnce() async throws {
        let a = try episode("a")
        let transcriber = GatedTranscriber()
        transcriber.open()
        let queue = transcriptions(transcriber)
        queue.enqueue(a, file: file(a))
        queue.enqueue(a, file: file(a))
        try await settle { try library.transcriptSource(episodeID: a.id) != nil }
        await settle { queue.queued.isEmpty && !queue.isRunning(a.id) }
        XCTAssertEqual(transcriber.calls, 1)
    }

    /// Low Power Mode, on the phone: nothing starts until it ends.
    func testAPausedQueueWaitsToBeResumed() async throws {
        let a = try episode("a")
        let transcriber = GatedTranscriber()
        transcriber.open()
        let queue = transcriptions(transcriber)
        var paused = true
        queue.isPaused = { paused }
        queue.enqueue(a, file: file(a))
        queue.enqueue(a, file: file(a))
        try? await Task.sleep(for: .milliseconds(20))
        XCTAssertEqual(transcriber.calls, 0)
        XCTAssertEqual(queue.queued, [a.id], "queued once")
        paused = false
        queue.resume()
        try await settle { try library.transcriptSource(episodeID: a.id) != nil }
        XCTAssertEqual(transcriber.calls, 1)
    }

    /// Checked when its turn comes, not when it was queued.
    func testTurningTheSettingOffSkipsWhatIsQueued() async throws {
        let a = try episode("a"), b = try episode("b")
        let transcriber = GatedTranscriber()
        let queue = transcriptions(transcriber)
        queue.enqueue(a, file: file(a))
        queue.enqueue(b, file: file(b))
        await settle { queue.progress[a.id] != nil }
        try library.setAutoTranscribesDownloads(false)
        transcriber.open()
        await settle { queue.queued.isEmpty && !queue.isRunning(a.id) }
        try? await Task.sleep(for: .milliseconds(20))
        XCTAssertEqual(transcriber.calls, 1)
        XCTAssertNil(try library.transcriptSource(episodeID: b.id))
    }

    func testAShowTurnedToNeverSkipsWhatIsQueued() async throws {
        let a = try episode("a"), b = try episode("b")
        let transcriber = GatedTranscriber()
        let queue = transcriptions(transcriber)
        queue.enqueue(a, file: file(a))
        queue.enqueue(b, file: file(b))
        await settle { queue.progress[a.id] != nil }
        try library.setAutoTranscribes(false, podcastID: podcast)
        transcriber.open()
        await settle { queue.queued.isEmpty && !queue.isRunning(a.id) }
        try? await Task.sleep(for: .milliseconds(20))
        XCTAssertEqual(transcriber.calls, 1)
        XCTAssertNil(try library.transcriptSource(episodeID: b.id))
    }

    /// One asked for on the transcript screen is already running; the queue
    /// doesn't start a second.
    func testAQueuedEpisodeAlreadyRunningIsNotStartedAgain() async throws {
        let a = try episode("a")
        let transcriber = GatedTranscriber()
        let queue = transcriptions(transcriber)
        let asked = queue.start(a, file: file(a))
        queue.enqueue(a, file: file(a))
        transcriber.open()
        _ = try await asked.value
        await settle { queue.queued.isEmpty }
        try? await Task.sleep(for: .milliseconds(20))
        XCTAssertEqual(transcriber.calls, 1)
    }
}
