import Foundation
import XCTest

@testable import InstallerCore

final class LibraryTests: MacTestCase {
    let suite = UUID().uuidString

    override func tearDownWithError() throws {
        UserDefaults.standard.removePersistentDomain(forName: suite)
        try super.tearDownWithError()
    }

    @MainActor func library() -> Library {
        Library(installer: installer(), defaults: UserDefaults(suiteName: suite)!)
    }

    @MainActor func testSaysWhatEachPluginIsAndCanDo() async throws {
        try GitHub.publish([
            GitHub.release("Billionaire", "1.0.0", beta: true),
            GitHub.release("Moono", "1.1.0"),
            GitHub.release("Moonquake", "1.0.0"),
            GitHub.release("Polymoon", "1.0.0"),
            GitHub.release("Quokka", "1.0.0"),
            GitHub.release("Trucks", "1.0.0"),
        ])
        try putInPlace("Moono", "1.0.0")
        try putInPlace("Moonquake", "1.0.0")
        try putInPlace("Polymoon", "1.1.0")
        try makeBundle(at: plugIns.appending(path: "VST3/Quokka.vst3"), "Quokka", "1.0.0")
        let library = library()

        await library.refresh()

        XCTAssertEqual(
            library.plugins.map { "\($0.name): \($0.status); \($0.action?.rawValue ?? "-")" },
            [
                "Billionaire: Only in beta; -",
                "Moono: 1.0.0 installed, 1.1.0 available; Update",
                "Moonquake: 1.0.0 installed; -",
                "Polymoon: 1.1.0 installed; -",
                "Quokka: 1.0.0 installed, one format missing; Repair",
                "Trucks: 1.0.0 available; Install",
            ])
        XCTAssertEqual(library.updates.map(\.name), ["Moono", "Quokka"])
        XCTAssertFalse(library.isBusy)
        XCTAssertNil(library.problem)
    }

    @MainActor func testTheChannelIsStableUntilChosenAndThenRemembered() async throws {
        try GitHub.publish([GitHub.release("Moono", "1.0.0", beta: true)])
        let library = library()
        await library.refresh()
        XCTAssertEqual(library.channel, .stable)
        XCTAssertEqual(library.plugins.map(\.status), ["Only in beta"])

        library.choose(.beta)

        XCTAssertEqual(library.plugins.map(\.status), ["1.0.0 beta available"])
        XCTAssertEqual(self.library().channel, .beta)
    }

    @MainActor func testInstallingShowsItInstalledAndAsksForARestart() async throws {
        try GitHub.publish([GitHub.release("Moono", "1.0.0")])
        _ = try await offer("Moono", "1.0.0")
        let library = library()
        await library.refresh()
        XCTAssertFalse(library.needsRestart)

        await library.install(library.plugins)

        XCTAssertNil(library.problem)
        XCTAssertEqual(library.plugins.map(\.status), ["1.0.0 installed"])
        XCTAssertTrue(library.needsRestart)
        XCTAssertNil(library.working)
        XCTAssertFalse(library.isBusy)
    }

    @MainActor func testOneFailedUpdateDoesNotStopTheRest() async throws {
        try GitHub.publish([GitHub.release("Moono", "1.1.0"), GitHub.release("Quokka", "1.1.0")])
        _ = try await offer("Quokka", "1.1.0")
        try putInPlace("Moono", "1.0.0")
        try putInPlace("Quokka", "1.0.0")
        let library = library()
        await library.refresh()

        await library.install(library.updates)

        XCTAssertEqual(library.problem, "Moono: \(InstallerError.refused(status: 404).localizedDescription)")
        XCTAssertEqual(
            library.plugins.map(\.status), ["1.0.0 installed, 1.1.0 available", "1.1.0 installed"])
        XCTAssertTrue(library.needsRestart)
    }

    @MainActor func testAFailureAloneNeedsNoRestart() async throws {
        try GitHub.publish([GitHub.release("Moono", "1.0.0")])
        let library = library()
        await library.refresh()
        await library.install(library.plugins)
        XCTAssertNotNil(library.problem)
        XCTAssertFalse(library.needsRestart)
    }

    @MainActor func testRemoves() async throws {
        try GitHub.publish([GitHub.release("Moono", "1.0.0")])
        try putInPlace("Moono", "1.0.0")
        let library = library()
        await library.refresh()

        await library.remove(try XCTUnwrap(library.plugins.first))

        XCTAssertNil(library.problem)
        XCTAssertEqual(library.plugins.map(\.status), ["1.0.0 available"])
        XCTAssertTrue(library.needsRestart)
    }

    @MainActor func testAFailedRefreshKeepsTheListAndTheNextClearsTheProblem() async throws {
        try GitHub.publish([GitHub.release("Moono", "1.0.0")])
        let library = library()
        await library.refresh()
        GitHub.answers = [:]

        await library.refresh()
        XCTAssertEqual(library.problem, InstallerError.refused(status: 404).localizedDescription)
        XCTAssertEqual(library.plugins.map(\.name), ["Moono"])

        try GitHub.publish([GitHub.release("Moono", "1.0.0")])
        await library.refresh()
        XCTAssertNil(library.problem)
    }

    @MainActor func testDoesOneThingAtATime() async throws {
        try GitHub.publish([GitHub.release("Moono", "1.0.0")])
        _ = try await offer("Moono", "1.0.0")
        let library = library()
        await library.refresh()

        let installing = Task { await library.install(library.plugins) }
        for _ in 0..<1000 where !library.isBusy { await Task.yield() }
        XCTAssertEqual(library.working, "Moono")
        await library.remove(try XCTUnwrap(library.plugins.first))
        await installing.value

        XCTAssertEqual(library.plugins.map(\.status), ["1.0.0 installed"])
    }
}
