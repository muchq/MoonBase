import XCTest
@testable import PodcastKit

/// A backup carries a library to another phone, whose row ids differ.
final class BackupTests: XCTestCase {
    private let mix = TimedMix(SoundMix([.pink: 0.5]), duration: 600)!
    private let playedAt = Date(timeIntervalSince1970: 1_700_000_000)

    private func empty() throws -> Library { try Library(database: Database(path: ":memory:")) }

    private func url(_ name: String) -> URL { URL(string: "https://x.test/\(name)?a=1&b=2")! }

    private func feed(_ show: String, _ guids: [String]) -> ParsedFeed {
        ParsedFeed(title: "Show \(show)", episodes: guids.enumerated().map { i, guid in
            ParsedEpisode(guid: guid, title: "Ep \(guid) <&\">", summary: "notes", audioURL: URL(string: "https://x.test/\(guid).mp3?q=1&r=2")!,
                          audioType: nil, audioLength: nil, duration: 3600,
                          publishedAt: Date(timeIntervalSince1970: Double(1000 - i)), artworkURL: nil, transcripts: [])
        })
    }

    @discardableResult
    private func subscribe(_ library: Library, _ show: String, _ guids: [String]) throws -> Int64 {
        let id = try library.addPodcast(feedURL: url(show), title: nil)
        try library.apply(feed(show, guids), to: id, validators: Validators(etag: "tag"), at: .now)
        return id
    }

    private func episode(_ library: Library, _ guid: String) throws -> Episode {
        try XCTUnwrap(library.podcasts().flatMap { try library.episodes(podcastID: $0.id) }.first { $0.guid == guid }, guid)
    }

    private func guids(_ items: [PlayableItem], in library: Library) throws -> [String] {
        try items.map { item in try item.episodeID.map { try XCTUnwrap(library.episode(id: $0)).guid } ?? "sound" }
    }

    /// Two shows, one filed and with its own settings, and something of everything.
    private func full() throws -> Library {
        let library = try empty()
        let a = try subscribe(library, "a", ["a1", "a2", "a3"])
        try subscribe(library, "b", ["b1", "b2"])
        try library.move(podcastID: a, to: library.createFolder(named: "News"))
        _ = try library.createFolder(named: "Empty")
        try library.setSpeed(1.5, podcastID: a)
        try library.setAutoDownload(true, podcastID: a)
        try library.setDeletesPlayed(false, podcastID: a)
        try library.setAutoTranscribes(true, podcastID: a)
        try library.setRandomPastel(.always, podcastID: a)
        try library.savePosition(120.5, episodeID: episode(library, "a1").id)
        try library.setPlayed(at: playedAt, episodeID: episode(library, "a2").id)
        try library.setSetting(.speed, to: "1.2")
        try library.setBackground(.landscape)
        try library.setStorageCap(5_000)
        try library.savePlaylist(MixedPlaylist(name: "Mixed", items: [.episode(episode(library, "b2").id), .sound(mix), .song(9)]))
        let player = Player(library: library, engine: FakeEngine())
        try player.play(episode(library, "a1"))
        try player.playLast(episode(library, "b1"))
        player.enqueueSound(mix, next: false)
        player.enqueueSongs([7], next: false)
        try player.playLast(episode(library, "a3"))
        return library
    }

    func testEverythingMovesToAnotherPhone() throws {
        let old = try full()
        let new = try empty()
        try new.remove(podcastID: subscribe(new, "gone", ["g1"]))
        // Ids on the new phone start elsewhere.
        try subscribe(new, "other", ["o1", "o2", "o3", "o4"])
        try new.importOPML(old.exportBackup(), replacingSettings: true)

        let (was, now) = (try old.subscriptions(), try new.subscriptions())
        XCTAssertEqual(now.folders, ["News", "Empty"])
        XCTAssertEqual(now.feeds.filter { $0.title != "Show other" }, was.feeds)
        let a = try XCTUnwrap(new.podcasts().first { $0.feedURL == url("a") })
        let b = try XCTUnwrap(new.podcasts().first { $0.feedURL == url("b") })
        XCTAssertEqual(a.folderID, try new.folders()[0].id)
        XCTAssertEqual(a.speed, 1.5)
        XCTAssertTrue(a.autoDownload)
        XCTAssertEqual(a.deletesPlayed, false)
        XCTAssertEqual(a.autoTranscribes, true)
        XCTAssertEqual(a.randomPastel, .always)
        XCTAssertNil(b.speed)
        XCTAssertEqual(a.validators, Validators(), "the first refresh must fetch the whole feed")

        let a1 = try episode(new, "a1")
        XCTAssertNotEqual(a1.id, try episode(old, "a1").id)
        XCTAssertEqual(a1.position, 120.5)
        XCTAssertEqual(a1.title, "Ep a1 <&\">")
        XCTAssertEqual(try episode(new, "a2").playedAt, playedAt)
        XCTAssertEqual(try new.setting(.speed), "1.2")
        XCTAssertEqual(try new.background(), .landscape)
        XCTAssertEqual(try new.storageCap(), 5_000)

        // Songs are ids from one phone's music library, so they stay behind.
        let list = try XCTUnwrap(new.mixedPlaylists().first)
        XCTAssertEqual(list.name, "Mixed")
        XCTAssertEqual(try guids(list.items, in: new), ["b2", "sound"])
        let player = Player(library: new, engine: FakeEngine())
        try player.restore()
        XCTAssertEqual(player.current?.guid, "a1")
        XCTAssertEqual(player.defaultSpeed, 1.2)
        XCTAssertEqual(try guids(player.pending, in: new), ["b1", "sound", "a3"])
        XCTAssertEqual(player.pending[1], .sound(mix))
    }

    func testEverySettingIsCopiedOrLeftOut() throws {
        let old = try empty()
        for key in SettingKey.allCases where key != .upNext && key != .mixedPlaylists { try old.setSetting(key, to: "1") }
        let new = try empty()
        try new.importOPML(old.exportBackup(), replacingSettings: true)
        for key in SettingKey.allCases { XCTAssertEqual(try new.setting(key), key.isBackedUp ? "1" : nil, key.rawValue) }
    }

    func testOtherAppsReadThePlainSubscriptions() throws {
        let library = try full()
        XCTAssertEqual(try OPML.parse(library.exportBackup()), try library.subscriptions())
        XCTAssertFalse(String(decoding: try library.exportOPML(), as: UTF8.self).contains("tippycasts:"), "no history in a plain export")
    }

    /// The refresh that follows fills in the rest and keeps the listening state.
    func testTheFirstRefreshKeepsWhatWasRestored() throws {
        let new = try empty()
        try new.importOPML(full().exportBackup(), replacingSettings: true)
        let a = try new.podcasts()[0]
        XCTAssertEqual(try new.apply(feed("a", ["a0", "a1", "a2", "a4"]), to: a.id, validators: Validators(), at: .now), 2)
        XCTAssertEqual(try episode(new, "a1").position, 120.5)
        XCTAssertEqual(try episode(new, "a1").summary, "notes")
        XCTAssertEqual(try episode(new, "a2").playedAt, playedAt)
        XCTAssertEqual(try episode(new, "a3").title, "Ep a3 <&\">", "gone from its feed, still queued")
        XCTAssertEqual(try new.pendingDownloads().map(\.guid), ["a0"], "only the latest, not the back catalog")
    }

    func testAFeedThatFailsAtFirstKeepsItsPlace() async throws {
        let new = try empty()
        try new.importOPML(full().exportBackup(), replacingSettings: true)
        let http = FakeHTTP()
        http.fail(url("a"), URLError(.timedOut))
        let refresher = Refresher(library: new, client: http)
        let failed = await refresher.refreshAll().failed
        XCTAssertTrue(failed.contains(try new.podcasts()[0].id))
        let player = Player(library: new, engine: FakeEngine())
        try player.restore()
        XCTAssertEqual(player.current?.guid, "a1")
        http.serve(url("a"), body: """
            <rss version="2.0"><channel><title>A</title><item><title>Now loaded</title><guid>a1</guid>
            <enclosure url="https://x.test/a1.mp3" type="audio/mpeg" length="1"/></item></channel></rss>
            """)
        _ = await refresher.refreshAll()
        XCTAssertEqual(try episode(new, "a1").title, "Now loaded")
        XCTAssertEqual(try episode(new, "a1").position, 120.5)
    }

    func testRestoringOntoALibraryLosesNothing() throws {
        let mine = try empty()
        let a = try subscribe(mine, "a", ["a1", "a2"])
        try subscribe(mine, "c", ["c1", "c2"])
        try mine.setSpeed(2, podcastID: a)
        try mine.savePosition(900, episodeID: episode(mine, "a1").id)
        try mine.setSetting(.speed, to: "0.8")
        try mine.savePlaylist(MixedPlaylist(name: "mixed", items: [.sound(mix)]))
        let player = Player(library: mine, engine: FakeEngine())
        try player.play(episode(mine, "c1"))
        try player.playLast(episode(mine, "c2"))
        let backup = try full().exportBackup()
        for _ in 1...2 { try player.importOPML(backup, replacingSettings: false) }

        XCTAssertEqual(try mine.podcasts().map(\.feedURL), [url("c"), url("a"), url("b")])
        XCTAssertEqual(try mine.podcast(id: a)?.speed, 2)
        XCTAssertEqual(try episode(mine, "a1").position, 900)
        XCTAssertEqual(try episode(mine, "a2").playedAt, playedAt, "it had no state here")
        XCTAssertEqual(try mine.setting(.speed), "0.8")
        XCTAssertEqual(try mine.background(), Background.none)
        XCTAssertEqual(try mine.mixedPlaylists().map(\.name), ["mixed"])
        XCTAssertEqual(player.current?.guid, "c1")
        XCTAssertEqual(try guids(player.pending, in: mine), ["c2", "b1", "sound", "a3"], "added once, after what was there")
    }

    /// `a1` at 120.5 and `a2` played in the backup; here, `guid` is loaded.
    private func importWhileLoaded(_ guid: String, at position: TimeInterval) throws -> (Library, Player, FakeEngine) {
        let mine = try empty()
        try subscribe(mine, "a", ["a1", "a2"])
        let engine = FakeEngine()
        let player = Player(library: mine, engine: engine)
        try player.play(episode(mine, guid))
        engine.currentTime = position
        try player.importOPML(full().exportBackup(), replacingSettings: false)
        return (mine, player, engine)
    }

    func testAnUntouchedLoadedEpisodeMovesToItsRestoredPlace() throws {
        let (mine, player, _) = try importWhileLoaded("a1", at: 0)
        XCTAssertEqual(player.position, 120.5)
        player.pause()
        XCTAssertEqual(try episode(mine, "a1").position, 120.5)
    }

    func testAnUntouchedLoadedEpisodeCanTurnOutPlayed() throws {
        let (mine, player, _) = try importWhileLoaded("a2", at: 0)
        XCTAssertEqual(player.current?.playedAt, playedAt)
        player.pause()
        XCTAssertEqual(try episode(mine, "a2").playedAt, playedAt)
    }

    /// Heard since the last save, so the library doesn't know yet.
    func testAStartedLoadedEpisodeStaysWhereItIs() throws {
        for guid in ["a1", "a2"] {
            let (mine, player, engine) = try importWhileLoaded(guid, at: 7)
            XCTAssertEqual(engine.currentTime, 7)
            XCTAssertNil(player.current?.playedAt)
            XCTAssertEqual(try episode(mine, guid).position, 7)
            XCTAssertNil(try episode(mine, guid).playedAt)
        }
    }

    func testAReplayStaysAReplay() throws {
        let old = try full()
        try old.setUpNext([.replayEpisode(episode(old, "a2").id), .episode(episode(old, "b1").id)])
        let new = try empty()
        try new.importOPML(old.exportBackup())
        XCTAssertEqual(try new.upNext(), [.replayEpisode(try episode(new, "a2").id), .episode(try episode(new, "b1").id)])
    }

    func testKeepingSettingsStillSetsUpAddedShows() throws {
        let mine = try empty()
        try subscribe(mine, "c", ["c1"])
        try mine.importOPML(full().exportBackup(), replacingSettings: false)
        let a = try XCTUnwrap(mine.podcasts().first { $0.feedURL == url("a") })
        XCTAssertEqual(a.speed, 1.5)
        XCTAssertTrue(a.autoDownload)
        XCTAssertEqual(a.deletesPlayed, false)
        XCTAssertEqual(a.autoTranscribes, true)
        XCTAssertEqual(a.randomPastel, .always)
        XCTAssertNil(try mine.setting(.speed), "the app's own were kept")
    }

    func testAnUnstartedEpisodeHereTakesItsPlace() throws {
        let mine = try empty()
        try subscribe(mine, "a", ["a1"])
        try mine.importOPML(full().exportBackup())
        XCTAssertEqual(try episode(mine, "a1").position, 120.5)
    }

    func testAYesReplacesSettings() throws {
        let mine = try empty()
        let a = try subscribe(mine, "a", ["a1"])
        try mine.setSpeed(2, podcastID: a)
        try mine.setSetting(.speed, to: "0.8")
        try mine.setThumbPiano(true)
        let engine = FakeEngine()
        let player = Player(library: mine, engine: engine)
        try player.importOPML(full().exportBackup(), replacingSettings: true)
        XCTAssertEqual(try mine.podcast(id: a)?.speed, 1.5)
        XCTAssertFalse(try mine.thumbPiano(), "off in the backup")
        XCTAssertEqual(player.defaultSpeed, 1.2)
        XCTAssertEqual(player.current?.guid, "a1")
        XCTAssertEqual(player.speed, 1.5)
        XCTAssertEqual(engine.loaded?.1, 120.5)
        XCTAssertFalse(player.isPlaying)
    }

    func testOnlyABackupOntoALibraryAsks() throws {
        let library = try full()
        let (backup, plain) = (try library.exportBackup(), try library.exportOPML())
        XCTAssertTrue(try library.asksBeforeImporting(backup))
        XCTAssertFalse(try library.asksBeforeImporting(plain))
        XCTAssertFalse(try empty().asksBeforeImporting(backup))
    }

    func testAPhotoBackgroundIsAskedForAgain() throws {
        let old = try empty()
        try old.setBackground(.photo)
        let backup = try old.exportBackup()
        let new = try empty()
        try new.setBackground(.space)
        XCTAssertTrue(try new.importOPML(backup, replacingSettings: true))
        XCTAssertEqual(try new.background(), .space, "there's no photo to show")
        XCTAssertFalse(try new.importOPML(backup), "settings were kept")
        XCTAssertFalse(try old.importOPML(backup, replacingSettings: true), "it's here already")
    }

    func testANewerBackupIsRefusedWhole() throws {
        let backup = String(decoding: try full().exportBackup(), as: UTF8.self)
        let newer = Data(backup.replacingOccurrences(of: "version=\"1\">", with: "version=\"2\">").utf8)
        let new = try empty()
        XCTAssertThrowsError(try new.importOPML(newer)) { XCTAssertEqual($0 as? BackupError, .newer) }
        XCTAssertEqual(try new.podcasts(), [])
    }

    func testADamagedBackupChangesNothing() throws {
        let backup = String(decoding: try full().exportBackup(), as: UTF8.self)
        let damaged = backup.replacingOccurrences(of: "Mixed", with: " ")
        XCTAssertNotEqual(backup, damaged)
        let new = try empty()
        XCTAssertThrowsError(try new.importOPML(Data(damaged.utf8), replacingSettings: true))
        XCTAssertEqual(try new.podcasts(), [])
        XCTAssertNil(try new.setting(.speed))
    }

    func testAnEpisodeOnDiskIsNotTaken() throws {
        let backup = String(decoding: try full().exportBackup(), as: UTF8.self)
        let new = try empty()
        try new.importOPML(Data(backup.replacingOccurrences(of: "https://x.test/a1.mp3", with: "file:///etc/a1.mp3").utf8))
        let kept = try new.podcasts().flatMap { try new.episodes(podcastID: $0.id) }.map(\.guid)
        XCTAssertFalse(kept.contains("a1"))
        XCTAssertTrue(kept.contains("a2"))
    }

    func testYearsOfListeningFit() throws {
        let old = try empty()
        let padding = String(repeating: "x", count: 4000)
        let id = try subscribe(old, "a", (1...3000).map { "\($0)\(padding)" })
        try old.setSetting(.speed, to: "1.2")
        try old.markAllPlayedForTesting(podcastID: id, at: playedAt)
        let new = try empty()
        let backup = try old.exportBackup()
        XCTAssertGreaterThan(backup.count, 10_000_000)
        try new.importOPML(backup, replacingSettings: true)
        XCTAssertEqual(try new.episodes(podcastID: new.podcasts()[0].id).filter(\.isPlayed).count, 3000)
    }
}

private extension Library {
    func markAllPlayedForTesting(podcastID: Int64, at date: Date) throws {
        try transaction {
            for episode in try episodes(podcastID: podcastID) { try setPlayed(at: date, episodeID: episode.id) }
        }
    }
}
