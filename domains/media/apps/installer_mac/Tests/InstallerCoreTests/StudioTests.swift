import Foundation
import XCTest

@testable import InstallerCore

/// MuchQ Studio, which is an app and no plug-in.
final class StudioTests: MacTestCase {
    let suite = UUID().uuidString
    var app: URL { applications.appending(path: "MuchQ-Studio.app") }

    override func tearDownWithError() throws {
        UserDefaults.standard.removePersistentDomain(forName: suite)
        try super.tearDownWithError()
    }

    @MainActor func library(isOpen: @escaping @Sendable (String) -> Bool = { _ in false }) async -> Library {
        let library = Library(installer: installer(isOpen: isOpen), defaults: UserDefaults(suiteName: suite)!)
        await library.refresh()
        return library
    }

    func put(_ version: String, in folder: URL) throws {
        let app = folder.appending(path: "MuchQ-Studio.app")
        try makeBundle(at: app, "MuchQ-Studio", version, identifier: "com.muchq.studio")
    }

    func version(in folder: URL) -> String? {
        let plist = folder.appending(path: "MuchQ-Studio.app/Contents/Info.plist")
        return NSDictionary(contentsOf: plist)?["CFBundleShortVersionString"] as? String
    }

    @MainActor func testIsListedFirstUnderItsOwnHeading() async throws {
        try GitHub.publish([
            GitHub.release("Airy", "1.0.0", isEffect: true), GitHub.release("Moono", "1.0.0"), try offerStudio("0.1.0"),
        ])
        let library = await library()
        XCTAssertEqual(library.sections.map(\.title), ["Apps", "Instruments", "Effects"])
        XCTAssertEqual(library.sections.map { $0.plugins.map(\.name) }, [["MuchQ Studio"], ["Moono"], ["Airy"]])
        XCTAssertEqual(library.plugins, library.sections.flatMap(\.plugins))
    }

    @MainActor func testOneWithNothingForAMacIsNotListed() async throws {
        var release = try offerStudio("0.1.0")
        release["assets"] = (release["assets"] as? [[String: Any]])?.filter { ($0["name"] as? String)?.contains("linux") == true }
        try GitHub.publish([release])
        let library = await library()
        XCTAssertEqual(library.plugins, [])
    }

    @MainActor func testStableOffersItsBetasUntilItHasAStableVersion() async throws {
        try GitHub.publish([try offerStudio("0.1.0"), try offerStudio("0.2.0"), GitHub.release("Moono", "1.0.0", beta: true)])
        let before = await library()
        XCTAssertEqual(before.channel, .stable)
        XCTAssertEqual(before.plugins.map(\.status), ["0.2.0 beta available", "Only in beta: choose Beta to get it"])
        XCTAssertEqual(before.plugins.first?.news, ["Songs."])

        try GitHub.publish([try offerStudio("0.3.0", beta: false), try offerStudio("0.4.0")])
        let after = await library()
        XCTAssertEqual(after.plugins.map(\.status), ["0.3.0 available"])
        after.choose(.beta)
        XCTAssertEqual(after.plugins.map(\.status), ["0.4.0 beta available"])
    }

    @MainActor func testInstallsUpdatesAndRemovesWhateverFormatsAreChosen() async throws {
        try GitHub.publish([try offerStudio("0.1.0")])
        let first = await library()
        XCTAssertEqual(first.formats, [.vst3, .audioUnit])
        XCTAssertEqual(first.plugins.map(\.size), ["50 MB to download"])
        await first.install(first.plugins)
        XCTAssertNil(first.problem)
        XCTAssertEqual(version(in: applications), "0.1.0")
        XCTAssertEqual(first.plugins.map(\.status), ["0.1.0 installed, up to date"])
        XCTAssertEqual(first.plugins.map { $0.app?.path }, [app.path])

        try GitHub.publish([try offerStudio("0.1.0"), try offerStudio("0.2.0")])
        let second = await library()
        XCTAssertEqual(second.updates.map(\.name), ["MuchQ Studio"])
        await second.updateAll()
        XCTAssertNil(second.problem)
        XCTAssertEqual(version(in: applications), "0.2.0")
        // It had to be closed, so there is nothing to restart.
        XCTAssertNil(second.notice)

        await second.remove(second.plugins[0])
        XCTAssertNil(second.problem)
        XCTAssertNil(version(in: applications))
    }

    @MainActor func testOnePutInTheMainFolderByHandIsUpdatedThere() async throws {
        try put("0.1.0", in: sharedApplications)
        try GitHub.publish([try offerStudio("0.2.0")])
        let library = await library()
        await library.updateAll()
        XCTAssertNil(library.problem)
        XCTAssertEqual(version(in: sharedApplications), "0.2.0")
        XCTAssertNil(version(in: applications))
    }

    @MainActor func testWhileItIsOpenItIsLeftAloneAndThePluginsAreNot() async throws {
        try put("0.1.0", in: applications)
        try putInPlace("Moono", "1.0.0")
        _ = try await offer("Moono", "1.1.0")
        try GitHub.publish([try offerStudio("0.2.0"), GitHub.release("Moono", "1.1.0")])
        // A synth's app can be open.
        let library = await library(isOpen: { ["com.muchq.studio", "com.muchq.moono.app"].contains($0) })

        await library.updateAll()

        XCTAssertEqual(library.problemTitle, "MuchQ Studio is open")
        XCTAssertEqual(library.problem, "Save your song and quit it, then try again.")
        XCTAssertEqual(version(in: applications), "0.1.0")
        XCTAssertFalse(GitHub.requests.contains(Self.studioURL("0.2.0")), "It says so before the download.")
        XCTAssertEqual(library.plugins.map(\.status), ["0.1.0 installed, 0.2.0 beta available", "1.1.0 installed, up to date"])

        await library.remove(library.plugins[0])
        XCTAssertNotNil(library.problem)
        XCTAssertEqual(version(in: applications), "0.1.0")
    }

    @MainActor func testBeingOpenIsNotTheTitleWhenSomethingElseFailedToo() async throws {
        try put("0.1.0", in: applications)
        try putInPlace("Moono", "1.0.0")
        // With nothing to download.
        try GitHub.publish([try offerStudio("0.2.0"), GitHub.release("Moono", "1.1.0")])
        let library = await library(isOpen: { _ in true })

        await library.updateAll()
        XCTAssertEqual(library.problemTitle, "There was a problem")
        XCTAssertEqual(
            library.problem,
            """
            MuchQ Studio is open: Save your song and quit it, then try again.
            Moono: \(InstallerError.refused(status: 404).localizedDescription)
            """)

        // Nor for the next problem.
        await library.remove(library.plugins[0])
        XCTAssertEqual(library.problemTitle, "MuchQ Studio is open")
        await library.install([library.plugins[1]])
        XCTAssertEqual(library.problemTitle, "There was a problem")
    }

    @MainActor func testOpeningItDuringTheDownloadLeavesItAlone() async throws {
        try put("0.1.0", in: applications)
        try GitHub.publish([try offerStudio("0.2.0")])
        let library = await library(isOpen: { _ in
            GitHub.requests.contains(Self.studioURL("0.2.0"))
        })
        await library.updateAll()
        XCTAssertNotNil(library.problem)
        XCTAssertEqual(version(in: applications), "0.1.0")
    }

    @MainActor func testInstallAllLeavesItOutAndIsOfferedToOneWhoHasOnlyIt() async throws {
        try GitHub.publish([try offerStudio("0.1.0"), GitHub.release("Moono", "1.0.0")])
        let library = await library()
        XCTAssertEqual(library.installs.map(\.name), ["Moono"])
        XCTAssertFalse(library.hasInstalledPlugIns)

        await library.install([library.plugins[0]])
        XCTAssertEqual(library.installed.map(\.name), ["MuchQ Studio"])
        XCTAssertFalse(library.hasInstalledPlugIns)

        try putInPlace("Moono", "1.0.0")
        await library.refresh()
        XCTAssertTrue(library.hasInstalledPlugIns)
    }

    @MainActor func testSaysWhatStaysWhenItIsRemoved() async throws {
        try GitHub.publish([try offerStudio("0.1.0"), GitHub.release("Moono", "1.0.0")])
        try putInPlace("Moono", "1.0.0")
        let library = await library()
        XCTAssertEqual(library.plugins.map(\.keptByRemove), ["Your songs and settings stay.", "Your presets stay."])
        XCTAssertEqual(library.keptByRemoveAll, "Your presets stay.")
        try put("0.1.0", in: applications)
        await library.refresh()
        XCTAssertEqual(library.keptByRemoveAll, "Your presets and songs stay.")
    }

    func testItsPosterIsFoundByItsFolder() {
        XCTAssertEqual(["MuchQ Studio", "Moono"].map(Release.folder(of:)), ["studio", "moono"])
    }
}
