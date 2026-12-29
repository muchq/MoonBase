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
        GitHub.answers[release.package]?.dropsHalfway = true
        try await assertChangesNothing { try await self.installer().install(release) }
    }

    func testATruncatedPackageChangesNothing() async throws {
        try putInPlace("Moono", "1.0.0")
        let release = try await offer("Moono", "1.1.0")
        let body = GitHub.answers[release.package]!.body
        GitHub.answers[release.package]?.body = body.prefix(body.count / 2)
        try await assertChangesNothing(.unpackable("Moono")) { try await self.installer().install(release) }
    }

    func testAMissingPackageChangesNothing() async throws {
        try putInPlace("Moono", "1.0.0")
        let release = try await offer("Moono", "1.1.0")
        GitHub.answers[release.package]?.status = 404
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
}
