import XCTest
@testable import WordChains

// The games hub's JSON-text frames (smithy-cpp ADR-0018), as
// model/games.smithy and model/wordchain.smithy spell them and the web
// lobby (muchq.github.io src/utils/hubStream.ts) sends them.
final class HubWireTests: XCTestCase {

    private func text(_ command: HubCommand) -> String {
        String(decoding: command.encoded(), as: UTF8.self)
    }

    private func frame(_ json: String) throws -> HubFrame {
        try HubFrame.decode(Data(json.utf8))
    }

    // MARK: - Commands

    func testRoomCommandsAreBare() {
        XCTAssertEqual(text(.createRoom), #"{"event":"createRoom","payload":{}}"#)
        XCTAssertEqual(text(.joinRoom("AB12")), #"{"event":"joinRoom","payload":{"roomId":"AB12"}}"#)
        XCTAssertEqual(text(.leaveRoom), #"{"event":"leaveRoom","payload":{}}"#)
    }

    func testWordchainMovesRideTheirEnvelope() {
        XCTAssertEqual(text(.wordchain(.createInviteRace(letters: nil))), #"{"event":"wordchain","payload":{"move":{"createInviteRace":{}}}}"#)
        XCTAssertEqual(text(.wordchain(.createInviteRace(letters: 5))), #"{"event":"wordchain","payload":{"move":{"createInviteRace":{"letters":5}}}}"#)
        XCTAssertEqual(text(.wordchain(.joinGame("W1"))), #"{"event":"wordchain","payload":{"move":{"joinGame":{"gameId":"W1"}}}}"#)
        XCTAssertEqual(text(.wordchain(.startGame(letters: 5))), #"{"event":"wordchain","payload":{"move":{"startGame":{"letters":5}}}}"#)
        XCTAssertEqual(text(.wordchain(.leaveGame)), #"{"event":"wordchain","payload":{"move":{"leaveGame":{}}}}"#)
        XCTAssertEqual(text(.wordchain(.play("cord"))), #"{"event":"wordchain","payload":{"move":{"play":{"word":"cord"}}}}"#)
        XCTAssertEqual(text(.wordchain(.retract)), #"{"event":"wordchain","payload":{"move":{"retract":{}}}}"#)
        XCTAssertEqual(text(.wordchain(.declineRace)), #"{"event":"wordchain","payload":{"move":{"declineRace":{}}}}"#)
    }

    // Any letters is no field at all: the hub reads an absent one as any.
    func testASeekNamesItsLettersOrNone() {
        XCTAssertEqual(text(.wordchain(.seek(letters: nil))), #"{"event":"wordchain","payload":{"move":{"seek":{}}}}"#)
        XCTAssertEqual(text(.wordchain(.seek(letters: 5))), #"{"event":"wordchain","payload":{"move":{"seek":{"letters":5}}}}"#)
    }

    // MARK: - Frames

    func testSessionReadyNamesThePlayerAndAnyResumedRoom() throws {
        XCTAssertEqual(
            try frame(#"{"event":"sessionReady","payload":{"playerId":"bouncy-quokka","resumed":true,"roomId":"AB12"}}"#),
            .sessionReady(SessionReady(playerId: "bouncy-quokka", roomId: "AB12"))
        )
        XCTAssertEqual(
            try frame(#"{"event":"sessionReady","payload":{"playerId":"p","resumed":false}}"#),
            .sessionReady(SessionReady(playerId: "p", roomId: nil))
        )
    }

    // A room carries more than a race needs (geometry, stats, terms):
    // what it does not read, it ignores.
    func testRoomStateReadsPlayersTablesAndIgnoresTheRest() throws {
        let json = #"""
        {"event":"roomState","payload":{"roomId":"AB12","geometry":{"kind":"plane"},
          "players":[{"playerId":"alice","connected":true,"gamesPlayed":3,"gamesWon":1,"totalScore":0,
                      "table":{"game":"wordchain","gameId":"W1"}},
                     {"playerId":"bob","connected":false,"gamesPlayed":0,"gamesWon":0,"totalScore":0}],
          "games":[{"gameId":"W1","game":"wordchain","status":"waiting","playerCount":1},
                   {"gameId":"K1","game":"chess","status":"playing","playerCount":2,"terms":"3+2"}]}}
        """#
        XCTAssertEqual(try frame(json), .roomState(HubRoom(
            roomId: "AB12",
            players: [
                HubRoomPlayer(playerId: "alice", connected: true, table: HubTable(game: "wordchain", gameId: "W1")),
                HubRoomPlayer(playerId: "bob", connected: false, table: nil),
            ],
            games: [
                HubGameSummary(gameId: "W1", game: "wordchain", status: "waiting", playerCount: 1),
                HubGameSummary(gameId: "K1", game: "chess", status: "playing", playerCount: 2),
            ]
        )))
    }

    func testRefusalsLeavesAndTerminalExceptions() throws {
        XCTAssertEqual(try frame(#"{"event":"commandRejected","payload":{"reason":"\"cxrd\" is not a word here"}}"#),
                       .commandRejected("\"cxrd\" is not a word here"))
        XCTAssertEqual(try frame(#"{"event":"roomLeft","payload":{"roomId":"AB12"}}"#), .roomLeft("AB12"))
        XCTAssertEqual(try frame(#"{"event":"roomLeft","payload":{"roomId":""}}"#), .roomLeft(""))
        XCTAssertEqual(try frame(#"{"exception":"TooManySessions","payload":{"message":"slow down"}}"#),
                       .refused(exception: "TooManySessions", message: "slow down"))
        XCTAssertEqual(try frame(#"{"exception":"SeatConflict","payload":{}}"#),
                       .refused(exception: "SeatConflict", message: nil))
    }

    // Chat, the world, voice and every other game are the web lobby's:
    // the app has no use for them and reads past them.
    func testEventsTheAppDoesNotPlayAreIgnored() throws {
        XCTAssertEqual(try frame(#"{"event":"roomChat","payload":{"messageId":"m","playerId":"p","text":"hi","sentAtUnixMillis":1}}"#),
                       .ignored("roomChat"))
        XCTAssertEqual(try frame(#"{"event":"chess","payload":{"update":{"gameStarted":{}}}}"#), .ignored("chess"))
        XCTAssertEqual(try frame(#"{"event":"lobby","payload":{"update":{"playerLeft":{"playerId":"p"}}}}"#), .ignored("lobby"))
    }

    func testARacingViewHidesOtherLaddersAndCarriesTheClock() throws {
        let json = #"""
        {"event":"wordchain","payload":{"update":{"gameState":{"view":{
          "gameId":"W1","phase":"racing","start":"cold","target":"warm","par":5,
          "startedAtMs":1700000000000,"deadlineMs":1700000180000,"lexicon":"enable",
          "runners":[{"playerId":"alice","words":1,"left":false,"ladder":["cord"],"wins":0},
                     {"playerId":"bob","words":3,"left":false,"wins":2}],
          "racesPlayed":0}}}}}
        """#
        XCTAssertEqual(try frame(json), .wordchain(.view(WordchainView(
            gameId: "W1", phase: .racing, start: "cold", target: "warm", par: 5,
            startedAtMs: 1_700_000_000_000, deadlineMs: 1_700_000_180_000,
            runners: [
                WordchainRunner(playerId: "alice", words: 1, finishedAtMs: nil, left: false, ladder: ["cord"], wins: 0),
                WordchainRunner(playerId: "bob", words: 3, finishedAtMs: nil, left: false, ladder: nil, wins: 2),
            ],
            result: nil
        ))))
    }

    // A hub from before practice (#1730) sends no flag: a real race.
    func testAViewSaysWhetherItIsPractice() throws {
        func practice(_ flag: String) throws -> Bool? {
            let json = #"{"event":"wordchain","payload":{"update":{"gameState":{"view":{"gameId":"W1","phase":"racing","runners":[],"racesPlayed":0"# + flag + "}}}}}"
            guard case let .wordchain(.view(view)) = try frame(json) else { return nil }
            return view.isPractice
        }
        XCTAssertEqual(try practice(#","practice":true"#), true)
        XCTAssertEqual(try practice(#","practice":false"#), false)
        XCTAssertEqual(try practice(""), false)
    }

    // A seek's table carries the seek; any other table, none.
    func testAViewMayCarryASeek() throws {
        func seek(_ field: String) throws -> WordchainSeek? {
            let json = #"{"event":"wordchain","payload":{"update":{"gameJoined":{"view":{"gameId":"W1","phase":"waiting","runners":[],"racesPlayed":0,"practice":false"# + field + "}}}}}"
            guard case let .wordchain(.view(view)) = try frame(json) else { return nil }
            return view.seek
        }
        XCTAssertEqual(try seek(#","seek":{"letters":4,"deadlineMs":1700000090000,"expired":false}"#),
                       WordchainSeek(letters: 4, deadlineMs: 1_700_000_090_000, expired: false))
        XCTAssertEqual(try seek(#","seek":{"deadlineMs":1700000090000,"expired":true}"#),
                       WordchainSeek(letters: nil, deadlineMs: 1_700_000_090_000, expired: true))
        XCTAssertNil(try seek(""))
    }

    // The pool a seek waits in, as the hub names it (games_hub kQuickRoomId).
    func testThePoolIsTheHubsQuickRoom() {
        XCTAssertEqual(HubEndpoints.quickRoomId, "quick-wordchain")
    }

    // A hub from before #1732, or a race stored before puzzles kept their
    // ladder, sends none.
    func testAnOverViewMayCarryAShortestLadder() throws {
        func solution(_ field: String) throws -> [String]? {
            let json = #"{"event":"wordchain","payload":{"update":{"gameState":{"view":{"gameId":"W1","phase":"over","runners":[],"racesPlayed":1"# + field + "}}}}}"
            guard case let .wordchain(.view(view)) = try frame(json) else { return nil }
            return view.solution
        }
        XCTAssertEqual(try solution(#","solution":["cold","cord","card","ward","warm"]"#), ["cold", "cord", "card", "ward", "warm"])
        XCTAssertNil(try solution(""))
    }

    // An older hub sends none of these.
    func testAViewMayCarryAnInvitationItsRuleAndWhoSitsOut() throws {
        func view(_ fields: String, runner: String = "") throws -> WordchainView? {
            let json = #"{"event":"wordchain","payload":{"update":{"gameState":{"view":{"gameId":"W1","phase":"over","runners":[{"playerId":"cy","words":0,"left":false,"wins":0"#
                + runner + #"}],"racesPlayed":1"# + fields + "}}}}}"
            guard case let .wordchain(.view(view)) = try frame(json) else { return nil }
            return view
        }
        let asked = try view(
            #","firstFinishWins":true,"nextRace":{"askedBy":"al","letters":5,"seconds":180,"expiresAtMs":9,"accepted":["al"],"declined":["bo"]}"#,
            runner: #","sittingOut":true"#)
        XCTAssertEqual(asked?.nextRace, WordchainNextRace(askedBy: "al", letters: 5, expiresAtMs: 9, accepted: ["al"], declined: ["bo"]))
        XCTAssertEqual(asked?.firstFinishWins, true)
        XCTAssertEqual(asked?.runners.first?.sittingOut, true)
        let older = try view("")
        XCTAssertNil(older?.nextRace)
        XCTAssertNil(older?.firstFinishWins)
        XCTAssertNil(older?.runners.first?.sittingOut)
    }

    func testAnOverViewCarriesTheResult() throws {
        let json = #"""
        {"event":"wordchain","payload":{"update":{"gameJoined":{"view":{
          "gameId":"W1","phase":"over","start":"cold","target":"warm","par":5,
          "runners":[{"playerId":"bob","words":4,"finishedAtMs":1700000009000,"left":true,"ladder":["word","worm","warm"],"wins":1}],
          "result":{"ending":"timeout","winners":["bob"],"standings":["bob"]},"racesPlayed":1}}}}}
        """#
        let expected = WordchainView(
            gameId: "W1", phase: .over, start: "cold", target: "warm", par: 5, startedAtMs: nil, deadlineMs: nil,
            runners: [WordchainRunner(playerId: "bob", words: 4, finishedAtMs: 1_700_000_009_000, left: true, ladder: ["word", "worm", "warm"], wins: 1)],
            result: WordchainResult(ending: .timeout, winners: ["bob"])
        )
        XCTAssertEqual(try frame(json), .wordchain(.view(expected)))
    }

    func testTableLifecycleUpdates() throws {
        XCTAssertEqual(try frame(#"{"event":"wordchain","payload":{"update":{"gameLeft":{"gameId":"W1"}}}}"#), .wordchain(.left))
        XCTAssertEqual(try frame(#"{"event":"wordchain","payload":{"update":{"gameCreated":{"gameId":"W2","createdBy":"bob"}}}}"#),
                       .wordchain(.other))
        XCTAssertEqual(try frame(#"{"event":"wordchain","payload":{"update":{"gameEnded":{"result":{"ending":"finished","winners":[],"standings":[]}}}}}"#),
                       .wordchain(.other))
    }

    func testSessionMintIsReadFromItsJSON() throws {
        let session = try JSONDecoder().decode(HubSession.self, from: Data(#"{"playerId":"p","ticket":"t","resumeToken":"r"}"#.utf8))
        XCTAssertEqual(session, HubSession(playerId: "p", ticket: "t", resumeToken: "r"))
        let limited = try JSONDecoder().decode(HubSession.self, from: Data(#"{"minIosVersion":"1.0.17","playerId":"p","resumeToken":"r","ticket":"t"}"#.utf8))
        XCTAssertEqual(limited.minIosVersion, "1.0.17")
    }

    // The resume token is the player: a mint offers it when there is one,
    // and asks for a new player with an empty body when there is not.
    func testTheMintOffersTheResumeTokenOrNothing() throws {
        XCTAssertEqual(String(decoding: HubEndpoints.mintBody(resumeToken: "r-1"), as: UTF8.self), #"{"resumeToken":"r-1"}"#)
        XCTAssertEqual(String(decoding: HubEndpoints.mintBody(resumeToken: nil), as: UTF8.self), "{}")
    }

    // The subprotocol picks the hub's JSON-text frame mode; any other and
    // the hub speaks binary event-stream frames this client can't read.
    func testThePlaySocketSpeaksTheJsonTextSubprotocol() {
        XCTAssertEqual(HubEndpoints.subprotocol, "smithy.eventstream.v1+json")
    }

    // The mint names who asks, for the hub's metrics: the app and its
    // version, or the app alone when the bundle has none.
    func testTheMintNamesTheAppAndItsVersion() {
        let play = URL(string: "wss://api.muchq.com/games/v2/play")!
        XCTAssertEqual(HubEndpoints.sessionURL(play: play, client: "ios/0.1.9").absoluteString,
                       "https://api.muchq.com/games/v2/session?client=ios/0.1.9")
        XCTAssertEqual(HubEndpoints.client(info: ["CFBundleShortVersionString": "0.1.9"]), "ios/0.1.9")
        XCTAssertEqual(HubEndpoints.client(info: [:]), "ios")
        XCTAssertEqual(HubEndpoints.client(info: nil), "ios")
    }

    func testEndpointsFollowThePlayURL() {
        let play = URL(string: "wss://api.muchq.com/games/v2/play")!
        XCTAssertEqual(HubEndpoints.sessionURL(play: play, client: nil).absoluteString, "https://api.muchq.com/games/v2/session")
        XCTAssertEqual(HubEndpoints.socketURL(play: play, ticket: "a b+c").absoluteString,
                       "wss://api.muchq.com/games/v2/play?ticket=a%20b%2Bc")
        let local = URL(string: "ws://localhost:2015/games/v2/play")!
        XCTAssertEqual(HubEndpoints.sessionURL(play: local, client: nil).absoluteString, "http://localhost:2015/games/v2/session")
    }
}
