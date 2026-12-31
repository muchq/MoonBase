import Foundation
import XCTest

@testable import InstallerCore

final class InstallTests: MacTestCase {
    let preset = "Library/Audio/Presets/MuchQ/Moono/Mine.aupreset"

    func assertInstalled(_ plugin: String, _ version: String, file: StaticString = #filePath, line: UInt = #line) {
        for path in Self.paths(plugin) {
            let plist = plugIns.appending(path: "\(path)/Contents/Info.plist")
            let found = NSDictionary(contentsOf: plist)?["CFBundleShortVersionString"] as? String
            XCTAssertEqual(found, version, path, file: file, line: line)
        }
    }

    /// Runs `body`, which has to fail and leave the player's home as it was.
    func assertChangesNothing(
        _ expected: InstallerError? = nil, file: StaticString = #filePath, line: UInt = #line,
        _ body: () async throws -> Void
    ) async throws {
        let before = try everything()
        XCTAssertFalse(before.isEmpty, file: file, line: line)
        await assertThrows(expected, file: file, line: line, body)
        XCTAssertEqual(try everything(), before, file: file, line: line)
    }

    func testInstallsBothFormats() async throws {
        let release = try await offer("Moono", "1.0.0")
        try await installer().install(release)
        assertInstalled("Moono", "1.0.0")
        try execute("/usr/bin/codesign", "--verify", "--strict", plugIns.appending(path: "VST3/Moono.vst3").path)
    }

    func testUpdatesOneInstalledByHand() async throws {
        try putInPlace("Moono", "0.0.1")
        let leftover = plugIns.appending(path: "VST3/Moono.vst3/Contents/old")
        try Data("old".utf8).write(to: leftover)
        let release = try await offer("Moono", "1.0.0")

        try await installer().install(release)

        assertInstalled("Moono", "1.0.0")
        XCTAssertFalse(FileManager.default.fileExists(atPath: leftover.path))
    }

    func testRepairsAMissingFormat() async throws {
        try makeBundle(at: plugIns.appending(path: "VST3/Moono.vst3"), "Moono", "1.0.0")
        let release = try await offer("Moono", "1.0.0")
        try await installer().install(release)
        assertInstalled("Moono", "1.0.0")
    }

    func testAnInterruptedDownloadChangesNothing() async throws {
        try putInPlace("Moono", "1.0.0")
        let release = try await offer("Moono", "1.1.0")
        GitHub.answers[release.package.url]?.dropsHalfway = true
        try await assertChangesNothing { try await self.installer().install(release) }
    }

    func testATruncatedPackageChangesNothing() async throws {
        try putInPlace("Moono", "1.0.0")
        let release = try await offer("Moono", "1.1.0")
        let body = GitHub.answers[release.package.url]!.body
        GitHub.answers[release.package.url]?.body = body.prefix(body.count / 2)
        try await assertChangesNothing(.unpackable("Moono")) { try await self.installer().install(release) }
    }

    func testAMissingPackageChangesNothing() async throws {
        try putInPlace("Moono", "1.0.0")
        let release = try await offer("Moono", "1.1.0")
        GitHub.answers[release.package.url]?.status = 404
        try await assertChangesNothing(.refused(status: 404)) { try await self.installer().install(release) }
    }

    func testAnUntrustedBundleChangesNothing() async throws {
        try putInPlace("Moono", "1.0.0")
        let release = try await offer("Moono", "1.1.0")
        for format in ["vst3", "component"] {
            let installer = installer { bundle in
                if bundle.pathExtension == format { throw CocoaError(.featureUnsupported) }
            }
            try await assertChangesNothing(.untrusted("Moono")) { try await installer.install(release) }
        }
    }

    func testTheWrongPluginChangesNothing() async throws {
        try putInPlace("Moono", "1.0.0")
        let release = try await offer("Moono", "1.1.0") { payload in
            for path in Self.paths("Moono") {
                try self.makeBundle(at: payload.appending(path: path), "Moono", "1.1.0", identifier: "com.muchq.trucks")
            }
        }
        try await assertChangesNothing(.notAsOffered("Moono")) { try await self.installer().install(release) }
    }

    func testTheWrongVersionChangesNothing() async throws {
        try putInPlace("Moono", "1.0.0")
        let release = try await offer("Moono", "1.2.0") { payload in
            for path in Self.paths("Moono") {
                try self.makeBundle(at: payload.appending(path: path), "Moono", "1.1.0")
            }
        }
        try await assertChangesNothing(.notAsOffered("Moono")) { try await self.installer().install(release) }
    }

    func testTheWrongFormatChangesNothing() async throws {
        try putInPlace("Moono", "1.0.0")
        for only in Self.paths("Moono") {
            let release = try await offer("Moono", "1.1.0") { payload in
                let bundle = self.root.appending(path: UUID().uuidString).appending(path: only)
                try self.makeBundle(at: bundle, "Moono", "1.1.0")
                for path in Self.paths("Moono") {
                    try FileManager.default.copyItem(at: bundle, to: payload.appending(path: path))
                }
            }
            try await assertChangesNothing(.notAsOffered("Moono")) { try await self.installer().install(release) }
        }
    }

    func testALinkInPlaceOfABundleChangesNothing() async throws {
        try putInPlace("Moono", "1.0.0")
        let elsewhere = root.appending(path: "elsewhere")
        try makeBundle(at: elsewhere, "Moono", "1.1.0")
        let release = try await offer("Moono", "1.1.0") { payload in
            for path in Self.paths("Moono") {
                try FileManager.default.createSymbolicLink(
                    at: payload.appending(path: path), withDestinationURL: elsewhere)
            }
        }
        try await assertChangesNothing(.notAsOffered("Moono")) { try await self.installer().install(release) }
    }

    func testAnOlderVersionChangesNothing() async throws {
        try putInPlace("Moono", "1.1.0")
        let release = try await offer("Moono", "1.0.0")
        try await assertChangesNothing(.older("Moono")) { try await self.installer().install(release) }
    }

    func testAVersionOlderThanEitherFormatChangesNothing() async throws {
        try makeBundle(at: plugIns.appending(path: "VST3/Moono.vst3"), "Moono", "1.0.0")
        try makeBundle(at: plugIns.appending(path: "Components/Moono.component"), "Moono", "1.1.0")
        let release = try await offer("Moono", "1.0.0")
        try await assertChangesNothing(.older("Moono")) { try await self.installer().install(release) }
    }

    func testReplacesBothFormatsOrNeither() async throws {
        try putInPlace("Moono", "1.0.0")
        let release = try await offer("Moono", "1.1.0")
        let components = plugIns.appending(path: "Components")
        try execute("/bin/chmod", "a-w", components.path)
        try await assertChangesNothing(.cannotChange(reason: "Permission denied")) { try await self.installer().install(release) }

        try execute("/bin/chmod", "u+w", components.path)
        try await installer().install(release)
        assertInstalled("Moono", "1.1.0")
    }

    func testAFailedFirstInstallLeavesNeitherFormat() async throws {
        let release = try await offer("Moono", "1.0.0")
        try FileManager.default.createDirectory(at: plugIns, withIntermediateDirectories: true)
        // In the way of the Components folder.
        try Data("x".utf8).write(to: plugIns.appending(path: "Components"))
        try await assertChangesNothing { try await self.installer().install(release) }
    }

    func testLeavesSomeoneElsesBundleAlone() async throws {
        try putInPlace("Trucks", "1.0.0", identifier: "com.example.trucks")
        let release = try await offer("Trucks", "1.1.0")
        let notOurs = InstallerError.notOurs(plugIns.appending(path: "VST3/Trucks.vst3").path)
        try await assertChangesNothing(notOurs) { try await self.installer().install(release) }
        try await assertChangesNothing(notOurs) { try self.installer().remove("Trucks") }
    }

    func testLeavesALinkToABuildAlone() async throws {
        let build = root.appending(path: "build.vst3")
        try makeBundle(at: build, "Moono", "1.0.0")
        let link = plugIns.appending(path: "VST3/Moono.vst3")
        try FileManager.default.createDirectory(
            at: link.deletingLastPathComponent(), withIntermediateDirectories: true)
        try FileManager.default.createSymbolicLink(at: link, withDestinationURL: build)
        let release = try await offer("Moono", "1.1.0")
        await assertThrows(.notOurs(link.path)) { try await self.installer().install(release) }
        await assertThrows(.notOurs(link.path)) { try self.installer().remove("Moono") }
        XCTAssertEqual(try FileManager.default.destinationOfSymbolicLink(atPath: link.path), build.path)
    }

    func testPresetsAndOtherPluginsSurviveAnUpdateAndARemoval() async throws {
        let presetFile = home.appending(path: preset)
        try FileManager.default.createDirectory(
            at: presetFile.deletingLastPathComponent(), withIntermediateDirectories: true)
        try Data("mine".utf8).write(to: presetFile)
        try putInPlace("Quokka", "1.0.0")
        let others = try everything()
        try putInPlace("Moono", "1.0.0")
        let release = try await offer("Moono", "1.1.0")

        try await installer().install(release)
        assertInstalled("Moono", "1.1.0")
        try installer().remove("Moono")

        XCTAssertEqual(try everything(), others)
        for path in Self.paths("Moono") {
            XCTAssertFalse(FileManager.default.fileExists(atPath: plugIns.appending(path: path).path))
        }
    }

    func testRemovesBothFormatsOrNeither() async throws {
        try putInPlace("Moono", "1.0.0")
        try execute("/bin/chmod", "a-w", plugIns.appending(path: "Components").path)
        try await assertChangesNothing { try self.installer().remove("Moono") }
    }

    func testRemovesTheOnlyFormatThere() throws {
        try makeBundle(at: plugIns.appending(path: "Components/Moono.component"), "Moono", "1.0.0")
        try installer().remove("Moono")
        XCTAssertEqual(try everything(), [:])
    }

    // MARK: Choosing the formats

    /// Every bundle of ours in the player's home and the shared folder, with its version.
    func installed() -> [String: String] {
        let places = [
            "VST3": plugIns.appending(path: "VST3/Moono.vst3"),
            "Audio Unit": plugIns.appending(path: "Components/Moono.component"),
            "App": applications.appending(path: "Moono.app"),
            "Shared app": sharedApplications.appending(path: "Moono.app"),
        ]
        return places.compactMapValues {
            NSDictionary(contentsOf: $0.appending(path: "Contents/Info.plist"))?["CFBundleShortVersionString"] as? String
        }
    }

    func testInstallsOnlyTheFormatsAskedForAndDownloadsNoMore() async throws {
        let releases = [try await offerSynth("Moono", "1.0.0"), try await offerSynth("Moono", "1.1.0")]
        let names: [Format: String] = [.vst3: "VST3", .audioUnit: "Audio Unit", .app: "App"]
        for formats: Set<Format> in [[.vst3], [.audioUnit], [.app], [.vst3, .app], Set(Format.allCases)] {
            for release in releases {
                GitHub.authorizations = []
                try await installer().install(release, as: formats)
                XCTAssertEqual(
                    installed(),
                    Dictionary(uniqueKeysWithValues: formats.map { (names[$0]!, release.version.description) }))
                XCTAssertEqual(GitHub.authorizations.count, release.downloads(for: formats).count, formats.titles)
            }
            try installer().remove("Moono")
            XCTAssertEqual(installed(), [:])
        }
    }

    func testInstallsEveryFormatOrNone() async throws {
        try putInPlace("Moono", "1.0.0")
        try makeBundle(at: applications.appending(path: "Moono.app"), "Moono", "1.0.0")
        let release = try await offerSynth("Moono", "1.1.0")
        try execute("/bin/chmod", "a-w", applications.path)
        try await assertChangesNothing(.cannotChange(reason: "Permission denied")) {
            try await self.installer().install(release, as: Set(Format.allCases))
        }
        try await assertChangesNothing(.cannotChange(reason: "Permission denied")) {
            try self.installer().remove("Moono")
        }
        try execute("/bin/chmod", "u+w", applications.path)

        for url in [release.package.url, appURL("Moono", "1.1.0")] { GitHub.answers[url]?.dropsHalfway = true }
        for formats: Set<Format> in [[.vst3], [.audioUnit], [.app], [.vst3, .app], [.audioUnit, .app]] {
            try await assertChangesNothing { try await self.installer().install(release, as: formats) }
        }
    }

    func testRemovesBothAppsOrNothing() async throws {
        try putInPlace("Moono", "1.0.0")
        let shared = sharedApplications.appending(path: "Moono.app")
        for app in [applications.appending(path: "Moono.app"), shared] { try makeBundle(at: app, "Moono", "1.0.0") }
        // Writable, but can't be moved.
        try execute("/bin/chmod", "+a", "everyone deny delete", shared.path)
        defer { try? execute("/bin/chmod", "-N", shared.path) }

        try await assertChangesNothing(.cannotChange(reason: "Permission denied")) {
            try self.installer().remove("Moono")
        }
        XCTAssertEqual(installed()["Shared app"], "1.0.0")
    }

    func testAnAppThePlayerCannotChangeDoesNotHoldUpTheRest() async throws {
        try makeBundle(at: sharedApplications.appending(path: "Moono.app"), "Moono", "1.0.0")
        let release = try await offerSynth("Moono", "1.1.0")
        for locked in [sharedApplications, sharedApplications.appending(path: "Moono.app")] {
            try putInPlace("Moono", "1.0.0")
            try execute("/bin/chmod", "a-w", locked.path)
            XCTAssertEqual(installer().copy(of: "Moono").versions.count, 2)
            try await installer().install(release, as: Set(Format.allCases))
            XCTAssertEqual(
                installed(), ["VST3": "1.1.0", "Audio Unit": "1.1.0", "App": "1.1.0", "Shared app": "1.0.0"])
            try installer().remove("Moono")
            XCTAssertEqual(installed(), ["Shared app": "1.0.0"])
            try execute("/bin/chmod", "u+w", locked.path)
        }
    }

    func testTheNameInADownloadsAddressDoesNotMatter() async throws {
        let release = try await offer("Moono", "1.0.0")
        let elsewhere = URL(string: "https://github.test/assets/1")!
        GitHub.answers[elsewhere] = GitHub.answers[release.package.url]
        try await installer().install(
            Release(
                plugin: "Moono", version: release.version, isBeta: false, changes: [],
                package: Download(url: elsewhere, size: 0), app: nil))
        XCTAssertEqual(installed(), ["VST3": "1.0.0", "Audio Unit": "1.0.0"])
    }

    func testABadAppChangesNothing() async throws {
        try putInPlace("Moono", "1.0.0")
        let release = try await offerSynth("Moono", "1.1.0")
        let all = Set(Format.allCases)
        try await assertChangesNothing(.untrusted("Moono")) {
            try await self.installer { bundle in
                if bundle.pathExtension == "app" { throw CocoaError(.featureUnsupported) }
            }.install(release, as: all)
        }
        // A plug-in's identifier isn't its app's.
        _ = try await offerSynth("Moono", "1.1.0", identifier: "com.muchq.moono")
        try await assertChangesNothing(.notAsOffered("Moono")) {
            try await self.installer().install(release, as: all)
        }
        let body = GitHub.answers[appURL("Moono", "1.1.0")]!.body
        GitHub.answers[appURL("Moono", "1.1.0")]?.body = body.prefix(body.count / 2)
        try await assertChangesNothing(.unpackable("Moono")) {
            try await self.installer().install(release, as: all)
        }
    }

    func testAnAppPutInTheMainFolderByHandIsUpdatedAndRemovedThere() async throws {
        try makeBundle(at: sharedApplications.appending(path: "Moono.app"), "Moono", "1.0.0")
        let release = try await offerSynth("Moono", "1.1.0")
        try await installer().install(release, as: [.app])
        XCTAssertEqual(installed(), ["Shared app": "1.1.0"])
        XCTAssertEqual(installer().copy(of: "Moono").app?.path, sharedApplications.appending(path: "Moono.app").path)
        try installer().remove("Moono")
        XCTAssertEqual(installed(), [:])
    }

    func testSomeoneElsesAppIsLeftAloneAndDoesNotHideOurPlugin() async throws {
        let theirs = sharedApplications.appending(path: "Moono.app")
        try makeBundle(at: theirs, "Moono", "9.0.0", identifier: "com.example.moono")
        try putInPlace("Moono", "1.0.0")
        XCTAssertEqual(installer().copy(of: "Moono").versions.count, 2)

        // Ours goes in the player's own folder, beside it.
        let release = try await offerSynth("Moono", "1.1.0")
        try await installer().install(release, as: Set(Format.allCases))
        XCTAssertEqual(
            installed(), ["VST3": "1.1.0", "Audio Unit": "1.1.0", "App": "1.1.0", "Shared app": "9.0.0"])
        try installer().remove("Moono")
        XCTAssertEqual(installed(), ["Shared app": "9.0.0"])

        let own = applications.appending(path: "Moono.app")
        try makeBundle(at: own, "Moono", "9.0.0", identifier: "com.example.moono")
        try await assertChangesNothing(.notOurs(own.path)) {
            try await self.installer().install(release, as: Set(Format.allCases))
        }
    }

    func testRemovesOneFormat() throws {
        try putInPlace("Moono", "1.0.0")
        try installer().remove("Moono", [.audioUnit])
        XCTAssertEqual(installed(), ["VST3": "1.0.0"])
    }
}
