import Foundation
import XCTest

@testable import InstallerCore

final class LibraryTests: MacTestCase {
    let suite = UUID().uuidString

    override func tearDownWithError() throws {
        UserDefaults.standard.removePersistentDomain(forName: suite)
        try super.tearDownWithError()
    }

    @MainActor func library(trust: @escaping @Sendable (URL) throws -> Void = { _ in }) -> Library {
        Library(installer: installer(trust: trust), defaults: UserDefaults(suiteName: suite)!)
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
        try makeBundle(at: plugIns.appending(path: "VST3/Billionaire.vst3"), "Billionaire", "1.0.0")
        try putInPlace("Moono", "1.0.0")
        try putInPlace("Moonquake", "1.0.0")
        try putInPlace("Polymoon", "1.1.0")
        try makeBundle(at: plugIns.appending(path: "VST3/Quokka.vst3"), "Quokka", "1.0.0")
        let library = library()

        await library.refresh()

        XCTAssertEqual(
            library.plugins.map { "\($0.name): \($0.status); \($0.action?.rawValue ?? "-")" },
            [
                "Billionaire: 1.0.0 installed; -",
                "Moono: 1.0.0 installed, 1.1.0 available; Update",
                "Moonquake: 1.0.0 installed, up to date; -",
                "Polymoon: 1.1.0 installed; -",
                "Quokka: 1.0.0 installed, Audio Unit missing; Add",
                "Trucks: 1.0.0 available; Install",
            ])
        XCTAssertEqual(
            library.plugins.map(\.summary),
            ["Installed", "Update to 1.1.0", "Installed", "Installed", "Audio Unit missing", "1.0.0"])
        XCTAssertEqual(library.updates.map(\.name), ["Moono", "Quokka"])
        XCTAssertFalse(library.isBusy)
        XCTAssertNil(library.problem)
    }

    @MainActor func testListsInstrumentsApartFromEffects() async throws {
        // Only a synth's release has an app.
        try GitHub.publish([
            GitHub.release("Zither", "1.0.0"), GitHub.release("Airy", "1.0.0", isEffect: true),
            GitHub.release("Gong", "1.0.0", beta: true), GitHub.release("Chorus", "1.0.0", beta: true, isEffect: true),
        ])
        let library = library()
        await library.refresh()
        for channel in Channel.allCases {
            library.choose(channel)
            XCTAssertEqual(library.sections.map(\.title), ["Instruments", "Effects"])
            XCTAssertEqual(library.sections.map { $0.plugins.map(\.name) }, [["Gong", "Zither"], ["Airy", "Chorus"]])
            // So that Install All and the first page follow the list.
            XCTAssertEqual(library.plugins, library.sections.flatMap(\.plugins))
        }
    }

    @MainActor func testShowsNoEmptySection() async throws {
        try GitHub.publish([GitHub.release("Quokka", "1.0.0", isEffect: true)])
        let library = library()
        XCTAssertEqual(library.sections.map(\.title), [])
        await library.refresh()
        XCTAssertEqual(library.sections.map(\.title), ["Effects"])
    }

    @MainActor func testASynthGoesByItsNewestVersionOfAll() async throws {
        // Those from before synths had apps.
        try GitHub.publish([
            GitHub.release("Moono", "1.9.0", isEffect: true), GitHub.release("Moono", "1.10.0", beta: true),
            GitHub.release("Moono", "1.0.0", isEffect: true),
        ])
        try putInPlace("Moono", "1.0.0")
        let library = library()
        await library.refresh()
        XCTAssertEqual(library.sections.map(\.title), ["Instruments"])
    }

    @MainActor func testTheChannelIsStableUntilChosenAndThenRemembered() async throws {
        try GitHub.publish([GitHub.release("Moono", "1.0.0", beta: true)])
        let library = library()
        await library.refresh()
        XCTAssertEqual(library.channel, .stable)
        XCTAssertEqual(library.plugins.map(\.status), ["Only in beta: choose Beta to get it"])
        XCTAssertEqual(library.plugins.map(\.summary), ["Only in beta"])

        library.choose(.beta)

        XCTAssertEqual(library.plugins.map(\.status), ["1.0.0 beta available"])
        XCTAssertEqual(library.plugins.map(\.summary), ["1.0.0 beta"])
        XCTAssertEqual(self.library().channel, .beta)
    }

    @MainActor func testInstallingShowsItInstalledAndAsksForARestart() async throws {
        try GitHub.publish([GitHub.release("Moono", "1.0.0")])
        _ = try await offer("Moono", "1.0.0")
        let library = library()
        await library.refresh()
        XCTAssertNil(library.notice)

        await library.install(library.plugins)

        XCTAssertNil(library.problem)
        XCTAssertEqual(library.plugins.map(\.status), ["1.0.0 installed, up to date"])
        XCTAssertNil(library.working)
        XCTAssertFalse(library.isBusy)
        await library.refresh()
        XCTAssertNotNil(library.notice)
    }

    @MainActor func testShowsHowFarAnInstallHasGot() async throws {
        try GitHub.publish(["Moono", "Quokka"].map { GitHub.release($0, "1.0.0") })
        _ = try await offer("Moono", "1.0.0")
        // The second, so it can't be showing how far the first got.
        let release = try await offer("Quokka", "1.0.0")
        let half = DispatchSemaphore(value: 0)
        let checked = DispatchSemaphore(value: 0)
        GitHub.answers[release.package.url]?.hold = half
        let library = library(trust: { if $0.lastPathComponent == "Quokka.vst3" { checked.wait() } })
        await library.refresh()
        XCTAssertNil(library.step)

        let installing = Task { await library.install(library.plugins) }
        for _ in 0..<1000 where library.working == nil { await Task.yield() }
        XCTAssertNotNil(library.step, "Says so before any of it arrives.")
        for _ in 0..<250 where library.working != "Quokka" || library.step?.fraction ?? 0 < 0.4 { try await Task.sleep(for: .milliseconds(20)) }
        XCTAssertEqual(library.step?.fraction ?? 0, 0.5, accuracy: 0.1)
        half.signal()
        for _ in 0..<250 where library.step != .installing { try await Task.sleep(for: .milliseconds(20)) }
        XCTAssertEqual(library.step, .installing)
        checked.signal()
        await installing.value

        XCTAssertNil(library.problem)
        XCTAssertNil(library.step)
        XCTAssertEqual(
            [Step.downloading(0), .downloading(0.426), .installing].map(\.title),
            ["Downloading 0%", "Downloading 43%", "Installing"])
    }

    @MainActor func testSaysHowBigEachIs() async throws {
        try GitHub.publish(["Moono", "Quokka", "Trucks"].map { GitHub.release($0, "1.1.0") })
        try putInPlace("Moono", "1.0.0")
        try putInPlace("Quokka", "1.1.0")
        for path in Self.paths("Moono") {
            try Data(count: 50_000_000).write(to: plugIns.appending(path: "\(path)/Contents/sound"))
        }
        let library = library()
        await library.refresh()

        // Both formats, and a little for the rest of each bundle.
        XCTAssertEqual(Double(library.plugins[0].onDisk), 100_000_000, accuracy: 2_000_000)
        XCTAssertEqual(
            library.plugins.map { $0.size.replacing(#/[0-9.]+ [kM]B on disk/#, with: "some on disk") },
            [
                "VST3 and Audio Unit, some on disk, 5 MB to download", "VST3 and Audio Unit, some on disk",
                "5 MB to download",
            ])
        library.choose(.app, true)
        XCTAssertEqual(
            library.plugins.map { $0.size.replacing(#/^.* on disk, /#, with: "") },
            ["10 MB to download", "5 MB to download", "10 MB to download"])
    }

    @MainActor func testOnlyARefreshLooksAtEveryPluginOnDisk() async throws {
        try GitHub.publish(["Moono", "Quokka"].map { GitHub.release($0, "1.0.0") })
        try putInPlace("Moono", "1.0.0")
        let library = library()
        await library.refresh()
        try putInPlace("Quokka", "1.0.0")

        library.choose(.beta)
        XCTAssertEqual(library.plugins.map(\.summary), ["Installed", "1.0.0"])
        await library.remove(library.plugins[0])
        XCTAssertEqual(library.plugins.map(\.summary), ["1.0.0", "1.0.0"])
        await library.refresh()
        XCTAssertEqual(library.plugins.map(\.summary), ["1.0.0", "Installed"])
    }

    @MainActor func testSaysEachThingThatFailed() async throws {
        try GitHub.publish([GitHub.release("Moono", "1.1.0"), GitHub.release("Quokka", "1.1.0")])
        try putInPlace("Moono", "1.0.0")
        try putInPlace("Quokka", "1.0.0")
        GitHub.answers[packageURL("Quokka", "1.1.0")] = GitHub.Answer(status: 503)
        let library = library()
        await library.refresh()
        await library.updateAll()
        let reasons = [404, 503].map { InstallerError.refused(status: $0).localizedDescription }
        XCTAssertEqual(library.problem, "Moono: \(reasons[0])\nQuokka: \(reasons[1])")
    }

    @MainActor func testUpdatingAllInstallsNothingNewAndShowsEachAsItFinishes() async throws {
        try GitHub.publish(["Moono", "Quokka", "Trucks"].map { GitHub.release($0, "1.1.0") })
        for plugin in ["Moono", "Quokka", "Trucks"] { _ = try await offer(plugin, "1.1.0") }
        try putInPlace("Moono", "1.0.0")
        try putInPlace("Quokka", "1.0.0")
        let hold = DispatchSemaphore(value: 0)
        let library = library(trust: { if $0.lastPathComponent == "Quokka.vst3" { hold.wait() } })
        await library.refresh()

        let updating = Task { await library.updateAll() }
        for _ in 0..<500 where library.working != "Quokka" { try await Task.sleep(for: .milliseconds(20)) }
        XCTAssertEqual(library.plugins.first?.status, "1.1.0 installed, up to date")
        hold.signal()
        await updating.value

        XCTAssertEqual(
            library.plugins.map(\.status),
            ["1.1.0 installed, up to date", "1.1.0 installed, up to date", "1.1.0 available"])
    }

    @MainActor func testOneFailedUpdateDoesNotStopTheRest() async throws {
        try GitHub.publish([GitHub.release("Moono", "1.1.0"), GitHub.release("Quokka", "1.1.0")])
        _ = try await offer("Quokka", "1.1.0")
        try putInPlace("Moono", "1.0.0")
        try putInPlace("Quokka", "1.0.0")
        let library = library()
        await library.refresh()

        await library.updateAll()

        XCTAssertEqual(library.problem, "Moono: \(InstallerError.refused(status: 404).localizedDescription)")
        XCTAssertEqual(
            library.plugins.map(\.status), ["1.0.0 installed, 1.1.0 available", "1.1.0 installed, up to date"])
        XCTAssertNotNil(library.notice)
    }

    @MainActor func testInstallAllInstallsWhatIsMissingAndUpdatesNothing() async throws {
        try GitHub.publish([
            GitHub.release("Magpie", "1.0.0", beta: true), GitHub.release("Moono", "1.1.0"),
            GitHub.release("Quokka", "1.0.0"), GitHub.release("Toasty", "1.0.0"), GitHub.release("Trucks", "1.0.0"),
        ])
        for plugin in ["Quokka", "Trucks"] { _ = try await offer(plugin, "1.0.0") }
        try putInPlace("Moono", "1.0.0")
        let library = library()
        await library.refresh()
        XCTAssertEqual(library.installs.map(\.name), ["Quokka", "Toasty", "Trucks"])
        XCTAssertEqual(library.installAllSize, "3 plug-ins, 15 MB")

        await library.installAll()

        XCTAssertEqual(
            library.plugins.map { "\($0.name): \($0.summary)" },
            [
                "Magpie: Only in beta", "Moono: Update to 1.1.0", "Quokka: Installed", "Toasty: 1.0.0",
                "Trucks: Installed",
            ])
        // One that fails doesn't stop the rest.
        XCTAssertEqual(library.problem, "Toasty: \(InstallerError.refused(status: 404).localizedDescription)")
    }

    @MainActor func testInstallAllLeavesOutWhatHasNoneOfTheChosenFormats() async throws {
        try GitHub.publish([GitHub.release("Moono", "1.0.0"), GitHub.release("Quokka", "1.0.0", isEffect: true)])
        let library = library()
        library.choose(.app, true)
        library.choose(.vst3, false)
        library.choose(.audioUnit, false)
        await library.refresh()
        XCTAssertEqual(library.installs.map(\.name), ["Moono"])
    }

    @MainActor func testSaysWhichOfSeveralItIsOn() async throws {
        try GitHub.publish(["Moono", "Quokka"].map { GitHub.release($0, "1.0.0") })
        _ = try await offer("Moono", "1.0.0")
        let release = try await offer("Quokka", "1.0.0")
        let half = DispatchSemaphore(value: 0)
        GitHub.answers[release.package.url]?.hold = half
        let library = library()
        await library.refresh()

        let installing = Task { await library.installAll() }
        for _ in 0..<500 where library.working != "Quokka" { try await Task.sleep(for: .milliseconds(20)) }
        XCTAssertEqual(library.progress, "Quokka, 2 of 2")
        half.signal()
        await installing.value
        XCTAssertNil(library.progress)

        // There is nothing to count with one.
        GitHub.answers[release.package.url]?.hold = half
        await library.remove(library.plugins[1])
        let alone = Task { await library.installAll() }
        for _ in 0..<500 where library.working != "Quokka" { try await Task.sleep(for: .milliseconds(20)) }
        XCTAssertEqual(library.working, "Quokka")
        XCTAssertNil(library.progress)
        half.signal()
        await alone.value
    }

    @MainActor func testAReasonTheyShareIsSaidOnce() async throws {
        let plugins = ["Moono", "Quokka", "Trucks"]
        try GitHub.publish(plugins.map { GitHub.release($0, "1.0.0") })
        let library = library()
        await library.refresh()
        await library.installAll()
        XCTAssertEqual(
            library.problem,
            "\(plugins.formatted()): \(InstallerError.refused(status: 404).localizedDescription)")
    }

    @MainActor func testALostConnectionStopsTheRest() async throws {
        try GitHub.publish(["Moono", "Quokka", "Trucks"].map { GitHub.release($0, "1.0.0") })
        for plugin in ["Moono", "Quokka", "Trucks"] { _ = try await offer(plugin, "1.0.0") }
        GitHub.answers[packageURL("Moono", "1.0.0")]?.dropsHalfway = true
        let library = library()
        await library.refresh()

        await library.installAll()

        XCTAssertFalse(GitHub.requests.contains(packageURL("Quokka", "1.0.0")))
        XCTAssertEqual(library.installed, [])
        XCTAssertEqual(library.problem?.hasPrefix("Moono: "), true)
        XCTAssertEqual(library.problem?.hasSuffix("\nThe other 2 weren’t tried."), true, library.problem ?? "")
        XCTAssertNil(library.progress)
    }

    @MainActor func testOneBadDownloadDoesNotStopTheRest() async throws {
        try GitHub.publish(["Moono", "Quokka"].map { GitHub.release($0, "1.0.0") })
        for plugin in ["Moono", "Quokka"] { _ = try await offer(plugin, "1.0.0") }
        GitHub.answers[packageURL("Moono", "1.0.0")]?.dropsHalfway = true
        let library = library()
        await library.refresh()

        // Either can happen while the rest of the internet is fine.
        for failure in [URLError.httpTooManyRedirects, .timedOut] {
            GitHub.answers[packageURL("Moono", "1.0.0")]?.failure = failure
            await library.installAll()
            XCTAssertEqual(library.installed.map(\.name), ["Quokka"], "\(failure)")
            XCTAssertEqual(library.problem?.hasPrefix("Moono: "), true)
            XCTAssertEqual(library.problem?.contains("tried"), false)
            await library.removeAll()
        }
    }

    @MainActor func testRemovesAnAppFromBothApplicationsFolders() async throws {
        try GitHub.publish([GitHub.release("Moono", "1.0.0")])
        for folder in [applications, sharedApplications] {
            try makeBundle(at: folder.appending(path: "Moono.app"), "Moono", "1.0.0")
        }
        let library = library()
        await library.refresh()

        await library.removeAll()

        XCTAssertNil(library.problem)
        XCTAssertEqual(library.installed, [])
        XCTAssertEqual(try FileManager.default.contentsOfDirectory(atPath: sharedApplications.path), [])
    }

    @MainActor func testRemoveAllRemovesEveryFormatAndLeavesTheRest() async throws {
        try GitHub.publish(["Moono", "Quokka", "Trucks"].map { GitHub.release($0, "1.0.0") })
        try putInPlace("Moono", "1.0.0")
        try makeBundle(at: applications.appending(path: "Moono.app"), "Moono", "1.0.0")
        try putInPlace("Quokka", "1.0.0")
        try putInPlace("Trucks", "1.0.0", identifier: "com.someone.trucks")
        let preset = home.appending(path: "Library/Audio/Presets/MuchQ/Moono/Mine.aupreset")
        try FileManager.default.createDirectory(
            at: preset.deletingLastPathComponent(), withIntermediateDirectories: true)
        try Data("mine".utf8).write(to: preset)
        let library = library()
        await library.refresh()
        XCTAssertEqual(library.installed.map(\.name), ["Moono", "Quokka"])

        await library.removeAll()

        XCTAssertNil(library.problem)
        XCTAssertEqual(library.installed, [])
        XCTAssertEqual(try FileManager.default.contentsOfDirectory(atPath: applications.path), [])
        XCTAssertEqual(
            try FileManager.default.contentsOfDirectory(atPath: plugIns.appending(path: "VST3").path), ["Trucks.vst3"])
        XCTAssertEqual(try Data(contentsOf: preset), Data("mine".utf8))
        XCTAssertNotNil(library.notice)
    }

    @MainActor func testAFailureAloneNeedsNoRestart() async throws {
        try GitHub.publish([GitHub.release("Moono", "1.0.0")])
        let library = library()
        await library.refresh()
        await library.install(library.plugins)
        XCTAssertNotNil(library.problem)
        XCTAssertNil(library.notice)
    }

    @MainActor func testRemoves() async throws {
        try GitHub.publish([GitHub.release("Moono", "1.0.0")])
        try putInPlace("Moono", "1.0.0")
        let library = library()
        await library.refresh()

        await library.remove(try XCTUnwrap(library.plugins.first))

        XCTAssertNil(library.problem)
        XCTAssertEqual(library.plugins.map(\.status), ["1.0.0 available"])
        XCTAssertNotNil(library.notice)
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
        for _ in 0..<1000 where library.working == nil { await Task.yield() }
        await library.remove(try XCTUnwrap(library.plugins.first))
        library.choose(.beta)
        library.choose(.app, true)
        XCTAssertEqual(library.formats, [.vst3, .audioUnit])
        XCTAssertTrue(library.isBusy)
        XCTAssertEqual(library.working, "Moono")
        XCTAssertEqual(library.channel, .stable)
        await installing.value

        XCTAssertEqual(library.plugins.map(\.status), ["1.0.0 installed, up to date"])
    }

    @MainActor func testWhatIsNewLeavesOutAnOlderVersion() async throws {
        try GitHub.publish([GitHub.release("Moono", "1.0.0"), GitHub.release("Moono", "1.1.0", beta: true)])
        let library = library()
        for (installed, news) in [("1.0.0", ["Something."]), ("1.1.0", [])] {
            try? FileManager.default.removeItem(at: plugIns)
            try putInPlace("Moono", installed)
            await library.refresh()
            XCTAssertEqual(library.plugins.first?.news, news, installed)
        }
    }

    @MainActor func testMixedVersionsAreNotUpToDateAndBetaBringsThemTogether() async throws {
        try GitHub.publish([GitHub.release("Moono", "1.0.0"), GitHub.release("Moono", "1.1.0", beta: true)])
        _ = try await offer("Moono", "1.1.0")
        try makeBundle(at: plugIns.appending(path: "VST3/Moono.vst3"), "Moono", "1.0.0")
        try makeBundle(at: plugIns.appending(path: "Components/Moono.component"), "Moono", "1.1.0")
        let library = library()
        await library.refresh()
        XCTAssertEqual(library.plugins.map(\.status), ["VST3 1.0.0, Audio Unit 1.1.0 installed"])
        XCTAssertEqual(library.plugins.map(\.action), [nil])
        XCTAssertEqual(library.plugins.map(\.news), [[]])

        library.choose(.beta)
        XCTAssertEqual(
            library.plugins.map(\.status), ["VST3 1.0.0, Audio Unit 1.1.0 installed, 1.1.0 beta available"])
        XCTAssertEqual(library.plugins.map(\.summary), ["Update to 1.1.0 beta"])
        await library.updateAll()

        XCTAssertNil(library.problem)
        XCTAssertEqual(library.plugins.map(\.status), ["1.1.0 installed, up to date"])
    }

    @MainActor func testCountsEachChangeThatWorked() async throws {
        try GitHub.publish(["Moono", "Quokka", "Trucks"].map { GitHub.release($0, "1.0.0") })
        try putInPlace("Moono", "1.0.0")
        try putInPlace("Quokka", "1.0.0")
        let library = library()
        await library.refresh()
        XCTAssertEqual(library.completed, 0)

        await library.remove(library.plugins[0])
        XCTAssertEqual(library.completed, 1)
        await library.remove(library.plugins[1])
        XCTAssertEqual(library.completed, 2)
        await library.install([library.plugins[2]])
        XCTAssertNotNil(library.problem)
        XCTAssertEqual(library.completed, 2)
    }

    // MARK: Choosing the formats

    @MainActor func testStartsWithBothPluginFormatsAndRemembersAnotherChoice() {
        let library = library()
        XCTAssertEqual(library.formats, [.vst3, .audioUnit])
        library.choose(.audioUnit, false)
        library.choose(.app, true)
        XCTAssertEqual(library.formats, [.vst3, .app])
        XCTAssertEqual(self.library().formats, [.vst3, .app])

        library.choose(.vst3, false)
        library.choose(.app, false)
        XCTAssertEqual(library.formats, [.app], "Something has to be chosen.")
        XCTAssertEqual(self.library().formats, [.app])
    }

    @MainActor func testOneWithTheChosenFormatsIsUpToDate() async throws {
        try GitHub.publish([GitHub.release("Moono", "1.0.0"), GitHub.release("Quokka", "1.0.0", isEffect: true)])
        for plugin in ["Moono", "Quokka"] {
            try makeBundle(at: plugIns.appending(path: "VST3/\(plugin).vst3"), plugin, "1.0.0")
        }
        let library = library()
        library.choose(.audioUnit, false)
        await library.refresh()
        XCTAssertEqual(library.plugins.map(\.status), ["1.0.0 installed, up to date", "1.0.0 installed, up to date"])
        XCTAssertEqual(library.updates.map(\.name), [])

        // Only a synth has one to miss.
        library.choose(.app, true)
        XCTAssertEqual(
            library.plugins.map(\.status), ["1.0.0 installed, App missing", "1.0.0 installed, up to date"])
        XCTAssertEqual(library.plugins.map(\.action), [.add, nil])
    }

    @MainActor func testAnUpdateKeepsToTheFormatsThereOrChosen() async throws {
        try GitHub.publish([GitHub.release("Moono", "1.1.0")])
        _ = try await offerSynth("Moono", "1.1.0")
        try putInPlace("Moono", "1.0.0")
        let library = library()
        // The Audio Unit is no longer chosen, but an old one left behind would be worse than a new one.
        library.choose(.audioUnit, false)
        await library.refresh()
        await library.updateAll()
        XCTAssertNil(library.problem)
        XCTAssertEqual(library.plugins.map(\.versions), [[.vst3: Version("1.1.0")!, .audioUnit: Version("1.1.0")!]])

        try FileManager.default.removeItem(at: plugIns)
        try makeBundle(at: plugIns.appending(path: "VST3/Moono.vst3"), "Moono", "1.0.0")
        await library.refresh()
        await library.updateAll()
        XCTAssertEqual(library.plugins.map(\.versions), [[.vst3: Version("1.1.0")!]])
    }

    @MainActor func testChangingTheChoiceDeletesNothingUntilAsked() async throws {
        try GitHub.publish([GitHub.release("Moono", "1.0.0")])
        try putInPlace("Moono", "1.0.0")
        let before = try everything()
        let library = library()
        await library.refresh()
        XCTAssertEqual(library.plugins.map(\.extra), [[]])
        library.choose(.audioUnit, false)
        await library.refresh()
        await library.updateAll()
        XCTAssertEqual(try everything(), before)
        XCTAssertEqual(library.plugins.map(\.extra), [[.audioUnit]])

        await library.remove(library.plugins[0], .audioUnit)
        XCTAssertNil(library.problem)
        XCTAssertEqual(library.plugins.map(\.versions), [[.vst3: Version("1.0.0")!]])
        XCTAssertEqual(library.plugins.map(\.extra), [[]])
    }

    @MainActor func testAnAppAloneCanBeOpenedAndNeedsNoRestart() async throws {
        try GitHub.publish([GitHub.release("Moono", "1.0.0"), GitHub.release("Quokka", "1.0.0", isEffect: true)])
        _ = try await offerSynth("Moono", "1.0.0")
        let library = library()
        library.choose(.app, true)
        library.choose(.vst3, false)
        library.choose(.audioUnit, false)
        await library.refresh()
        XCTAssertEqual(
            library.plugins.map(\.status), ["1.0.0 available", "No app: choose VST3 or Audio Unit to get it"])
        XCTAssertEqual(library.plugins.map(\.summary), ["1.0.0", "No app"])
        XCTAssertEqual(library.plugins.map(\.action), [.install, nil])
        XCTAssertEqual(library.plugins.map(\.app), [nil, nil])

        await library.install([library.plugins[0]])

        XCTAssertNil(library.problem)
        XCTAssertEqual(library.plugins[0].app?.path, applications.appending(path: "Moono.app").path)
        XCTAssertNil(library.notice)
        await library.remove(library.plugins[0])
        XCTAssertNil(library.problem)
        XCTAssertNil(library.notice)
        XCTAssertNil(library.plugins[0].app)
    }

    @MainActor func testSaysWhatToRestart() async throws {
        try GitHub.publish([GitHub.release("Moono", "1.1.0")])
        _ = try await offerSynth("Moono", "1.1.0")
        for (plugIn, app, notice) in [
            ("1.0.0", nil, "Restart your DAW to load the changes."),
            // One that was open is still the old one.
            ("1.1.0", "1.0.0", "Restart any app you updated to load the changes."),
            ("1.0.0", "1.0.0", "Restart your DAW, and any app you updated, to load the changes."),
        ] {
            try? FileManager.default.removeItem(at: plugIns)
            try? FileManager.default.removeItem(at: applications)
            try putInPlace("Moono", plugIn)
            if let app { try makeBundle(at: applications.appending(path: "Moono.app"), "Moono", app) }
            let library = library()
            await library.refresh()
            XCTAssertNil(library.notice)
            await library.updateAll()
            XCTAssertNil(library.problem)
            XCTAssertEqual(library.notice, notice)
        }
    }

    @MainActor func testSaysWhetherAllWouldBeUpdatedOrOnlyAddedTo() async throws {
        try GitHub.publish([GitHub.release("Moono", "1.0.0"), GitHub.release("Trucks", "1.1.0")])
        try putInPlace("Moono", "1.0.0")
        try putInPlace("Trucks", "1.1.0")
        let library = library()
        library.choose(.app, true)
        await library.refresh()
        XCTAssertEqual(library.updates.count, 2)
        XCTAssertEqual(library.updateAllTitle, "Add Missing Formats")
        try FileManager.default.removeItem(at: plugIns)
        try putInPlace("Trucks", "1.0.0")
        await library.refresh()
        XCTAssertEqual(library.updateAllTitle, "Update All")
    }

    @MainActor func testTheListCountsTheFormatsMissingWhereTheyWouldNotFit() async throws {
        try GitHub.publish([GitHub.release("Moono", "1.0.0")])
        try makeBundle(at: applications.appending(path: "Moono.app"), "Moono", "1.0.0")
        let library = library()
        await library.refresh()
        XCTAssertEqual(library.plugins.map(\.summary), ["2 formats missing"])
        XCTAssertEqual(library.plugins.map(\.status), ["1.0.0 installed, VST3 and Audio Unit missing"])
    }

    @MainActor func testShowsHowFarBothDownloadsHaveGot() async throws {
        try GitHub.publish([GitHub.release("Moono", "1.0.0")])
        let release = try await offerSynth("Moono", "1.0.0")
        let half = DispatchSemaphore(value: 0)
        GitHub.answers[try XCTUnwrap(release.app).url]?.hold = half
        let library = library()
        library.choose(.app, true)
        await library.refresh()
        let installing = Task { await library.install(library.plugins) }
        for _ in 0..<250 where library.step?.fraction ?? 0 < 0.7 { try await Task.sleep(for: .milliseconds(20)) }
        XCTAssertEqual(library.step?.fraction ?? 0, 0.75, accuracy: 0.05)
        half.signal()
        await installing.value
        XCTAssertNil(library.problem)
    }
}
