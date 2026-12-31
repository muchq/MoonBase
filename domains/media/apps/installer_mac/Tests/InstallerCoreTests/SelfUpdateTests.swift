import Foundation
import XCTest

@testable import InstallerCore

/// The app replacing itself while it runs.
final class SelfUpdateTests: MacTestCase {
    let suite = UUID().uuidString

    override func setUpWithError() throws {
        try super.setUpWithError()
        try makeBundle(at: itself, "MuchQInstaller", "1.0.0", identifier: "com.muchq.installer")
    }

    override func tearDownWithError() throws {
        UserDefaults.standard.removePersistentDomain(forName: suite)
        try super.tearDownWithError()
    }

    @MainActor func opened(
        trust: @escaping @Sendable (URL) throws -> Void = { _ in }
    ) async -> Library {
        let library = Library(installer: installer(trust: trust), defaults: UserDefaults(suiteName: suite)!)
        await library.refresh()
        return library
    }

    var version: String? {
        NSDictionary(contentsOf: itself.appending(path: "Contents/Info.plist"))?["CFBundleShortVersionString"] as? String
    }

    /// Presses the button, which has to say why not, leave the app as it was and not reopen it.
    @MainActor func assertRefuses(
        _ reason: InstallerError?, _ library: Library, file: StaticString = #filePath, line: UInt = #line
    ) async throws {
        XCTAssertNotNil(library.ownUpdate, file: file, line: line)
        let before = try everything()
        await library.updateItself { _ in XCTFail("reopened", file: file, line: line) }
        XCTAssertNotNil(library.problem, file: file, line: line)
        let problem = library.problem ?? ""
        if let reason { XCTAssertTrue(problem.hasPrefix(reason.localizedDescription), problem, file: file, line: line) }
        // One that can't update itself can't be mended by an update either.
        XCTAssertTrue(problem.hasSuffix("download it yourself from What’s New."), problem, file: file, line: line)
        XCTAssertEqual(try everything(), before, file: file, line: line)
        XCTAssertFalse(library.isBusy, file: file, line: line)
        XCTAssertFalse(library.isUpdatingItself, file: file, line: line)
    }

    @MainActor func testOffersTheNewestOnTheChannel() async throws {
        try GitHub.publish([
            offerItself("1.10.0"), offerItself("1.9.0"), offerItself("2.0.0", beta: true),
            GitHub.release("Moono", "3.0.0"),
        ])
        let library = await opened()

        XCTAssertEqual(library.ownUpdate?.version, Version("1.10.0"))
        XCTAssertEqual(
            library.ownUpdate?.page.absoluteString,
            "https://github.com/muchq/MoonBase/releases/tag/installer_mac-v1.10.0")
        // It isn't one of the plug-ins, or one of the things that Update All updates.
        XCTAssertEqual(library.plugins.map(\.name), ["Moono"])
        XCTAssertEqual(library.updates, [])

        library.choose(.beta)
        XCTAssertEqual(library.ownUpdate?.version, Version("2.0.0"))
        XCTAssertEqual(library.ownUpdate?.isBeta, true)
    }

    @MainActor func testOffersNothingUnlessItIsNewer() async throws {
        try GitHub.publish([offerItself("1.0.0")])
        var update = await opened().ownUpdate
        XCTAssertNil(update)

        // A beta stays until stable catches up.
        try FileManager.default.removeItem(at: itself)
        try makeBundle(at: itself, "MuchQInstaller", "1.1.0", identifier: "com.muchq.installer")
        update = await opened().ownUpdate
        XCTAssertNil(update)

        // Not running from an app, as in development.
        try FileManager.default.removeItem(at: itself)
        update = await opened().ownUpdate
        XCTAssertNil(update)
    }

    @MainActor func testReplacesItselfThenReopens() async throws {
        try GitHub.publish([offerItself("1.1.0")])
        let library = await opened()
        var reopened: [URL] = []

        await library.updateItself { app in
            XCTAssertEqual(self.version, "1.1.0")
            // Nothing else can start while it does.
            XCTAssertTrue(library.isBusy)
            XCTAssertTrue(library.isUpdatingItself)
            reopened.append(app)
        }

        XCTAssertNil(library.problem)
        XCTAssertEqual(reopened, [itself])
        try execute("/usr/bin/codesign", "--verify", "--strict", itself.path)
        XCTAssertEqual(try FileManager.default.contentsOfDirectory(atPath: applications.path), ["MuchQ Installer.app"])
    }

    @MainActor func testSaysSoIfItCannotReopen() async throws {
        try GitHub.publish([offerItself("1.1.0")])
        let library = await opened()

        await library.updateItself { _ in throw URLError(.cannotOpenFile) }

        XCTAssertEqual(version, "1.1.0")
        XCTAssertEqual(
            library.problem, "MuchQ Installer is updated. Quit and open it again to use the new version.")
        XCTAssertNil(library.ownUpdate)
        XCTAssertFalse(library.isBusy)
    }

    @MainActor func testAnInterruptedDownloadChangesNothing() async throws {
        try GitHub.publish([offerItself("1.1.0")])
        GitHub.answers[Self.ownURL("1.1.0")]?.dropsHalfway = true
        try await assertRefuses(nil, opened())
    }

    @MainActor func testADamagedDownloadChangesNothing() async throws {
        try GitHub.publish([offerItself("1.1.0")])
        GitHub.answers[Self.ownURL("1.1.0")]?.body = Data("not a zip".utf8)
        try await assertRefuses(.unpackable("MuchQ Installer"), opened())
    }

    @MainActor func testRefusesOneNobodyReleased() async throws {
        try GitHub.publish([offerItself("1.1.0")])
        try await assertRefuses(.untrusted("MuchQ Installer"), opened { try Trust.check($0) })
    }

    @MainActor func testRefusesAnotherVersionOrApp() async throws {
        try GitHub.publish([offerItself("1.1.0", saying: "1.0.5")])
        try await assertRefuses(.notAsOffered("MuchQ Installer"), opened())
        try GitHub.publish([offerItself("1.1.0", identifier: "com.muchq.moono.app")])
        try await assertRefuses(.notAsOffered("MuchQ Installer"), opened())
    }

    @MainActor func testRefusesOneThatThisMacIsTooOldFor() async throws {
        try GitHub.publish([offerItself("1.2.0", system: "99.0"), offerItself("1.1.0")])
        let library = await opened()
        let before = try everything()

        await library.updateItself { _ in XCTFail("reopened") }

        XCTAssertEqual(library.problem, InstallerError.needsNewerSystem("99.0").localizedDescription)
        XCTAssertEqual(try everything(), before)
        // It goes on to the newest one that might open.
        XCTAssertEqual(library.ownUpdate?.version, Version("1.1.0"))
        await library.refresh()
        XCTAssertEqual(library.ownUpdate?.version, Version("1.1.0"))
    }

    @MainActor func testShowsHowFarItHasGot() async throws {
        try GitHub.publish([offerItself("1.1.0")])
        let hold = DispatchSemaphore(value: 0)
        GitHub.answers[Self.ownURL("1.1.0")]?.hold = hold
        let library = await opened()

        let update = Task { await library.updateItself { _ in } }
        for _ in 1...500 where (library.step?.fraction ?? 0) < 0.4 { try await Task.sleep(for: .milliseconds(10)) }
        XCTAssertEqual(try XCTUnwrap(library.step?.fraction), 0.5, accuracy: 0.1)
        hold.signal()
        await update.value

        XCTAssertNil(library.problem)
        XCTAssertNil(library.step)
    }

    @MainActor func testRefusesToGoBackIfItWasReplacedMeanwhile() async throws {
        try GitHub.publish([offerItself("1.1.0")])
        let library = await opened()
        try FileManager.default.removeItem(at: itself)
        try makeBundle(at: itself, "MuchQInstaller", "1.2.0", identifier: "com.muchq.installer")
        try await assertRefuses(.older("MuchQ Installer"), library)
    }

    /// As when it is opened from Downloads, which macOS makes read-only.
    @MainActor func testSaysToMoveItIfItCannotBeReplacedThere() async throws {
        try GitHub.publish([offerItself("1.1.0")])
        let library = await opened()
        for locked in [applications, itself] {
            try execute("/bin/chmod", "u-w", locked.path)
            try await assertRefuses(.cannotReplaceItself(reason: "Permission denied"), library)
            try execute("/bin/chmod", "u+w", locked.path)
        }
        // It may be in /Applications already, where only an administrator can change it.
        XCTAssertTrue(library.problem?.contains("in your home folder") == true, library.problem ?? "")
        XCTAssertFalse(GitHub.requests.contains(Self.ownURL("1.1.0")), "it shouldn't download it first")
    }
}
