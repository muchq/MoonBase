import Foundation
import XCTest

@testable import InstallerCore

final class ListTests: MacTestCase {
    func plugins(_ channel: Channel) async throws -> [Plugin] {
        let installer = installer()
        let releases = try await installer.catalog().plugIns
        return installer.plugins(from: releases, on: channel, copies: installer.copies(of: releases))
    }

    func testListsEachPluginWithItsVersionsAndWhatChanged() async throws {
        try GitHub.publish([
            GitHub.release("Quokka", "1.0.0"),
            GitHub.release("Moono", "1.10.0", body: "In this version:\r\n\r\n- Louder,\r\n  too.\r\n- Wider.\r\n\r\n---\r\n\r\n- For macOS."),
            GitHub.release("Moono", "1.9.0"),
        ])
        try putInPlace("Moono", "1.9.0")

        let found = try await plugins(.stable)

        XCTAssertEqual(found.map(\.name), ["Moono", "Quokka"])
        XCTAssertEqual(found.map(\.installed), [Version("1.9.0"), nil])
        XCTAssertEqual(found.map(\.offered?.version), [Version("1.10.0"), Version("1.0.0")])
        XCTAssertEqual(found.first?.offered?.changes, ["Louder, too.", "Wider."])
        XCTAssertEqual(found.map(\.canInstall), [true, true])
    }

    func testReadsEveryPage() async throws {
        try GitHub.publish(
            [GitHub.release("Moono", "1.1.0")], [], [GitHub.release("Trucks", "1.0.0")])
        let found = try await plugins(.stable)
        XCTAssertEqual(found.map(\.name), ["Moono", "Trucks"])
    }

    func testListsOnlyPlugins() async throws {
        var noPackage = GitHub.release("Polymoon", "1.0.0")
        noPackage["assets"] = [[String: String]]()
        try GitHub.publish([
            noPackage,
            GitHub.release("TippyCasts", "1.0.0", tag: "podcasts-ios-v1.0.0"),
            GitHub.release("MuchQ-Plug-Ins", "2027.01.15", tag: "offline-v2027.01.15"),
            GitHub.release("Trucks", "1.0.0", draft: true),
            GitHub.release("../Moono", "1.0.0"),
            GitHub.release("Moono", "1.0", tag: "moono-v1.0"),
            GitHub.release("Quokka", "1.0.0"),
        ])
        let found = try await plugins(.beta)
        XCTAssertEqual(found.map(\.name), ["Quokka"])
    }

    func testSaysNothingChangedWhenTheReleaseDoesNot() async throws {
        try GitHub.publish([
            GitHub.release("Moono", "1.0.0", body: "For macOS 26 or later."),
            GitHub.release("Quokka", "1.0.0", body: NSNull()),
        ])
        let found = try await plugins(.stable)
        XCTAssertEqual(found.map(\.offered?.changes), [[], []])
    }

    func testARefusalIsNotAnEmptyList() async throws {
        GitHub.answers[GitHub.page(1)] = GitHub.Answer(status: 403, body: Data("[]".utf8))
        await assertThrows(.refused(status: 403)) { _ = try await self.plugins(.stable) }
    }

    func testSignsInOnlyForTheListAndOnlyWithAToken() async throws {
        let release = try await offer("Moono", "1.0.0")
        try GitHub.publish([GitHub.release("Moono", "1.0.0")])
        for installer in [installer(), installer(token: "secret")] {
            _ = try await installer.catalog()
            try await installer.install(release)
        }
        XCTAssertEqual(GitHub.authorizations, [nil, nil, "Bearer secret", nil])
    }

    func testStableNeverOffersABeta() async throws {
        try GitHub.publish([
            GitHub.release("Moono", "1.1.0", beta: true), GitHub.release("Moono", "1.0.0"),
            GitHub.release("Quokka", "1.0.0", beta: true),
        ])
        let found = try await plugins(.stable)
        XCTAssertEqual(found.map(\.name), ["Moono", "Quokka"])
        XCTAssertEqual(found.map(\.offered?.version), [Version("1.0.0"), nil])
        XCTAssertEqual(found.map(\.canInstall), [true, false])
    }

    func testBetaOffersTheNewestOfAll() async throws {
        try GitHub.publish([
            GitHub.release("Moono", "1.1.0", beta: true), GitHub.release("Moono", "1.2.0"),
            GitHub.release("Quokka", "1.0.0"), GitHub.release("Quokka", "1.1.0", beta: true),
        ])
        let found = try await plugins(.beta)
        XCTAssertEqual(found.map(\.offered?.version), [Version("1.2.0"), Version("1.1.0")])
    }

    func testPromotingABetaOffersItOnStable() async throws {
        try GitHub.publish([GitHub.release("Moono", "1.1.0", beta: true)])
        let before = try await plugins(.stable)
        try GitHub.publish([GitHub.release("Moono", "1.1.0")])
        let after = try await plugins(.stable)
        XCTAssertEqual(before.map(\.offered?.version), [nil])
        XCTAssertEqual(after.map(\.offered?.version), [Version("1.1.0")])
    }

    func testGoingBackToStableKeepsTheBeta() async throws {
        try GitHub.publish([GitHub.release("Moono", "1.1.0", beta: true), GitHub.release("Moono", "1.0.0")])
        try putInPlace("Moono", "1.1.0")
        let found = try await plugins(.stable)
        XCTAssertEqual(found.map(\.installed), [Version("1.1.0")])
        XCTAssertEqual(found.map(\.canInstall), [false])
    }

    func testOffersNothingWhenUpToDate() async throws {
        try GitHub.publish([GitHub.release("Moono", "1.0.0")])
        try putInPlace("Moono", "1.0.0")
        let found = try await plugins(.stable)
        XCTAssertEqual(found.map(\.canInstall), [false])
    }

    func testOffersToUpdateTheOlderFormat() async throws {
        try GitHub.publish([GitHub.release("Moono", "1.1.0")])
        try makeBundle(at: plugIns.appending(path: "VST3/Moono.vst3"), "Moono", "1.0.0")
        try makeBundle(at: plugIns.appending(path: "Components/Moono.component"), "Moono", "1.1.0")
        let found = try await plugins(.stable)
        XCTAssertEqual(found.map(\.installed), [Version("1.0.0")])
        XCTAssertEqual(found.map(\.canInstall), [true])
    }

    func testOffersToRepairAMissingFormat() async throws {
        try GitHub.publish([GitHub.release("Moono", "1.0.0")])
        try makeBundle(at: plugIns.appending(path: "VST3/Moono.vst3"), "Moono", "1.0.0")
        let found = try await plugins(.stable)
        XCTAssertEqual(found.map(\.canInstall), [true])
    }
}
