@testable import PodcastKit
import XCTest

/// What the transcribing screen says while speech becomes a transcript.
final class TranscribeProgressTests: XCTestCase {
    func testEachStageSaysWhatItIsDoing() {
        XCTAssertEqual(TranscribeProgress.preparing(0.3).label, "Downloading speech model…")
        XCTAssertEqual(TranscribeProgress.transcribing(0.3).label, "Transcribing…")
    }

    /// The number is apart from the label, so VoiceOver reads it once.
    func testAKnownFractionIsAWholePercent() {
        XCTAssertEqual(TranscribeProgress.transcribing(0.429).percent, "42%")
        XCTAssertEqual(TranscribeProgress.preparing(1).percent, "100%")
    }

    func testAnUnknownFractionHasNoPercent() {
        XCTAssertNil(TranscribeProgress.transcribing(nil).percent)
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
        XCTAssertEqual(TranscribeProgress.heard(through: 5, of: .infinity), .transcribing(nil))
        XCTAssertEqual(TranscribeProgress.heard(through: .nan, of: 100), .transcribing(nil))
    }
}

/// #1888: the bar never moves back.
final class TranscribeProgressOrderTests: XCTestCase {
    func testALowerShareInTheSameStageKeepsTheHigher() {
        XCTAssertEqual(TranscribeProgress.transcribing(0.4).after(.transcribing(0.5)), .transcribing(0.5))
        XCTAssertEqual(TranscribeProgress.preparing(0.2).after(.preparing(0.3)), .preparing(0.3))
        XCTAssertEqual(TranscribeProgress.transcribing(0.6).after(.transcribing(0.5)), .transcribing(0.6))
    }

    func testTranscribingFollowsPreparingFromZero() {
        XCTAssertEqual(TranscribeProgress.transcribing(0).after(.preparing(0.9)), .transcribing(0))
        XCTAssertEqual(TranscribeProgress.transcribing(0.1).after(nil), .transcribing(0.1))
    }

    func testPreparingNeverFollowsTranscribing() {
        XCTAssertEqual(TranscribeProgress.preparing(0.9).after(.transcribing(0.2)), .transcribing(0.2))
    }

    func testAnUnknownShareKeepsAKnownOne() {
        XCTAssertEqual(TranscribeProgress.transcribing(nil).after(.transcribing(0.5)), .transcribing(0.5))
        XCTAssertEqual(TranscribeProgress.transcribing(0.5).after(.transcribing(nil)), .transcribing(0.5))
    }
}

/// Runs owned by the app, not the screen that asked for them.
@MainActor
final class TranscriptionsTests: XCTestCase {
    private var library: Library!
    private var episode: Episode!
    private let file = URL(fileURLWithPath: "/downloads/a.mp3")

    override func setUp() async throws {
        library = try Library(database: Database(path: ":memory:"))
        let podcast = try library.addPodcast(feedURL: URL(string: "https://x.test/feed.xml")!, title: "Show")
        let parsed = ParsedEpisode(guid: "a", title: "a", summary: nil, audioURL: URL(string: "https://x.test/a.mp3")!,
                                   audioType: nil, audioLength: nil, duration: nil, publishedAt: nil, artworkURL: nil, transcripts: [])
        try library.apply(ParsedFeed(title: "Show", author: nil, episodes: [parsed]), to: podcast, validators: Validators(), at: Date())
        episode = try library.episodes(podcastID: podcast)[0]
    }

    private func transcriptions(_ transcriber: GatedTranscriber) -> Transcriptions {
        Transcriptions(transcripts: Transcripts(library: library, client: FakeHTTP()), transcriber: transcriber)
    }

    func testAskingAgainJoinsTheRunningTranscription() async throws {
        let transcriber = GatedTranscriber()
        let transcriptions = transcriptions(transcriber)
        let first = transcriptions.start(episode, file: file)
        let again = transcriptions.start(episode, file: file)
        XCTAssertEqual(first, again)
        transcriber.open()
        _ = try await first.value
        XCTAssertEqual(transcriber.calls, 1)
    }

    func testProgressShowsWhileRunningAndClearsOnceDone() async throws {
        let transcriber = GatedTranscriber()
        let transcriptions = transcriptions(transcriber)
        let run = transcriptions.start(episode, file: file)
        XCTAssertTrue(transcriptions.isRunning(episode.id))
        for _ in 0..<1000 where transcriptions.progress[episode.id] == nil { await Task.yield() }
        XCTAssertEqual(transcriptions.progress[episode.id], .transcribing(0.5))
        transcriber.open()
        _ = try await run.value
        XCTAssertFalse(transcriptions.isRunning(episode.id))
        XCTAssertNil(transcriptions.progress[episode.id])
        XCTAssertNil(transcriptions.run(for: episode.id))
    }

    /// Leaving the transcript stops waiting for the run, not the run itself.
    func testLeavingTheScreenDoesNotStopTheRun() async throws {
        let transcriber = GatedTranscriber()
        let transcriptions = transcriptions(transcriber)
        let run = transcriptions.start(episode, file: file)
        let screen = Task { try await run.value }
        screen.cancel()
        transcriber.open()
        let made = try await run.value
        XCTAssertEqual(made?.cues.map(\.text), ["heard"])
        XCTAssertEqual(try library.transcript(episodeID: episode.id)?.source, .onDevice)
    }
}

/// Reports halfway, then waits to be let through.
final class GatedTranscriber: Transcriber, @unchecked Sendable {
    private let lock = NSLock()
    private var count = 0
    private var opened = false
    private var waiting: CheckedContinuation<Void, Never>?

    var calls: Int { lock.withLock { count } }

    func open() {
        let resume = lock.withLock { () -> CheckedContinuation<Void, Never>? in
            opened = true
            defer { waiting = nil }
            return waiting
        }
        resume?.resume()
    }

    func cues(for file: URL, progress: @escaping @Sendable (TranscribeProgress) async -> Void) async throws -> [Cue] {
        lock.withLock { count += 1 }
        await progress(.transcribing(0.5))
        await withCheckedContinuation { gate in
            let now = lock.withLock { () -> Bool in
                if opened { return true }
                waiting = gate
                return false
            }
            if now { gate.resume() }
        }
        return [Cue(start: 0, end: 1, text: "heard")]
    }
}
