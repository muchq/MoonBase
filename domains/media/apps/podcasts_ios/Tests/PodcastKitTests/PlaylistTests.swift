import XCTest
@testable import PodcastKit

final class PlaylistTests: PlayerFixture {
    func testSaveEditReopenAndDeleteWithoutChangingPlaybackCopy() throws {
        let mix = try XCTUnwrap(TimedMix(SoundMix([.pink: 0.5]), duration: 120))
        var draft = MixedPlaylist(name: "  Bedtime ", items: [.episode(a.id), .sound(mix)])
        draft.append([.episode(a.id), .song(7), .song(7), .sound(mix)])
        try library.savePlaylist(draft)
        let reopened = try Library(database: Database(path: path))
        var saved = try XCTUnwrap(reopened.mixedPlaylists().first)
        XCTAssertEqual(saved.name, "Bedtime")
        XCTAssertEqual(saved.items, [.episode(a.id), .sound(mix), .song(7), .song(7), .sound(mix)])
        player.loadPlaylist(saved)
        saved.name = "Evening"
        saved.items.removeFirst()
        saved.items.swapAt(0, 1)
        try reopened.savePlaylist(saved)
        XCTAssertEqual(try library.mixedPlaylists(), [saved])
        try library.deletePlaylist(id: saved.id)
        XCTAssertTrue(try reopened.mixedPlaylists().isEmpty)
        XCTAssertEqual(player.pending, [.replayEpisode(a.id), .sound(mix), .song(7), .song(7), .sound(mix)])
    }

    func testPlayingAgainReplacesAnEditedQueueWithTheSavedOrder() throws {
        let list = MixedPlaylist(name: "Run", items: [.song(1), .episode(a.id), .song(2)])
        try library.savePlaylist(list)
        player.loadPlaylist(list)
        player.removeQueued(at: [0])
        player.playNext(b)
        XCTAssertEqual(player.pending, [.episode(b.id), .replayEpisode(a.id), .song(2)])
        let saved = try XCTUnwrap(library.mixedPlaylists().first)
        XCTAssertEqual(saved, list)
        player.loadPlaylist(saved)
        XCTAssertEqual(player.pending, [.song(1), .replayEpisode(a.id), .song(2)])
    }

    func testEditingWithTheSameNameAndChangingOnlyCaseUpdateOneList() throws {
        var list = MixedPlaylist(name: "Walk", items: [.song(7)])
        try library.savePlaylist(list)
        list.append([.episode(a.id)])
        try library.savePlaylist(list)
        XCTAssertEqual(try library.mixedPlaylists(), [list])
        list.name = "WALK"
        try library.savePlaylist(list)
        XCTAssertEqual(try library.mixedPlaylists(), [list])
    }

    func testReplayFinishedEpisodeAfterRelaunchWithoutChangingOrdinaryQueueRules() throws {
        try player.play(a)
        try player.setPlayed(true, episodeID: b.id)
        player.loadPlaylist(MixedPlaylist(name: "Replay", items: [.episode(b.id), .song(9)]))
        player = makePlayer()
        try player.restore()
        player.togglePlayPause()
        player.didFinish()
        XCTAssertEqual(player.current?.id, b.id)
        XCTAssertTrue(player.isPlaying)
        XCTAssertFalse(try XCTUnwrap(library.episode(id: b.id)).isPlayed)
        XCTAssertEqual(player.pending, [.song(9)])
    }

    func testRemovingPodcastPrunesOnlyItsEpisodesBeforeIDsCanBeReused() throws {
        let gone = try addPodcast(episode: "gone")
        let list = MixedPlaylist(name: "Mix", items: [.episode(gone.id), .song(UInt64(gone.id)), .episode(a.id)])
        try library.savePlaylist(list)
        _ = try library.remove(podcastID: gone.podcastID)
        let replacement = try addPodcast(episode: "new")
        XCTAssertEqual(replacement.id, gone.id)
        XCTAssertEqual(try library.mixedPlaylists().first?.items, [.song(UInt64(gone.id)), .episode(a.id)])
    }

    func testEmptyPlaylistAfterUnsubscribeCanBeRefilledWithoutLosingItsName() throws {
        let list = MixedPlaylist(name: "Commute", items: [.episode(a.id)])
        try library.savePlaylist(list)
        _ = try library.remove(podcastID: a.podcastID)
        var empty = try XCTUnwrap(library.mixedPlaylists().first)
        XCTAssertEqual(empty.id, list.id)
        XCTAssertEqual(empty.name, "Commute")
        XCTAssertTrue(empty.items.isEmpty)
        empty.append([.song(7)])
        try library.savePlaylist(empty)
        XCTAssertEqual(try library.mixedPlaylists(), [empty])
    }

    func testRejectsEmptyDuplicateOrMissingEntriesWithoutOverwriting() throws {
        let saved = MixedPlaylist(name: "Walk", items: [.song(7)])
        try library.savePlaylist(saved)
        XCTAssertThrowsError(try library.savePlaylist(MixedPlaylist(name: " walk ", items: [.song(8)])))
        XCTAssertThrowsError(try library.savePlaylist(MixedPlaylist(name: "  ", items: [.song(8)])))
        XCTAssertThrowsError(try library.savePlaylist(MixedPlaylist(name: "Empty", items: [])))
        XCTAssertThrowsError(try library.savePlaylist(MixedPlaylist(name: "Missing", items: [.episode(-1)])))
        XCTAssertEqual(try library.mixedPlaylists(), [saved])
    }
}
