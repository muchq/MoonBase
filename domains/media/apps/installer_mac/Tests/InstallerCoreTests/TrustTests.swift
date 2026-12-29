import Foundation
import XCTest

@testable import InstallerCore

/// The real signature check, on what other people signed and on a real release.
final class TrustTests: MacTestCase {
    let someoneElses = URL(filePath: "/System/Applications/Calculator.app")

    func testRefusesABuildNobodyReleased() async throws {
        let bundle = root.appending(path: "Moono.vst3")
        try makeBundle(at: bundle, "Moono", "1.0.0")
        // Each alone, so that neither is only covered by the other.
        for requirement in [Trust.ours, Trust.notarized] {
            await assertThrows { try Trust.check(bundle, meets: requirement) }
        }
        await assertThrows { try Trust.check(bundle) }
    }

    func testRefusesSomeoneElsesSignature() async throws {
        try Trust.check(someoneElses, meets: "anchor apple")
        await assertThrows { try Trust.check(self.someoneElses, meets: Trust.ours) }
        await assertThrows { try Trust.check(self.someoneElses) }
    }

    func testInstallsARealRelease() async throws {
        let source = "https://github.com/muchq/MoonBase/releases/download/moono-v1.0.0/Moono-1.0.0.pkg"
        let (body, response) = try await URLSession.shared.data(from: URL(string: source)!)
        XCTAssertEqual((response as? HTTPURLResponse)?.statusCode, 200)
        GitHub.answers[packageURL("Moono", "1.0.0")] = GitHub.Answer(body: body)
        try GitHub.publish([GitHub.release("Moono", "1.0.0")])
        let installer = installer { try Trust.check($0) }

        let offered = try await installer.releases()
        try await installer.install(try XCTUnwrap(offered.first))

        let found = installer.plugins(from: offered, on: .stable)
        XCTAssertEqual(found.map(\.installed), [Version("1.0.0")])
        XCTAssertEqual(found.map(\.canInstall), [false])

        // The package has to put it where this looks for it.
        let package = root.appending(path: "Moono.pkg")
        let expanded = root.appending(path: "expanded")
        try body.write(to: package)
        try execute("/usr/sbin/pkgutil", "--expand", package.path, expanded.path)
        let info = try String(contentsOf: expanded.appending(path: "Moono.pkg/PackageInfo"), encoding: .utf8)
        XCTAssertTrue(info.contains("install-location=\"/\(Installer.folder)\""), info)

        // The signature covers the version, so it can't be passed off as another.
        let bundle = plugIns.appending(path: "VST3/Moono.vst3")
        let plist = bundle.appending(path: "Contents/Info.plist")
        try Trust.check(bundle)
        try String(contentsOf: plist, encoding: .utf8).replacingOccurrences(of: "1.0.0", with: "9.0.0")
            .write(to: plist, atomically: true, encoding: .utf8)
        await assertThrows { try Trust.check(bundle) }
    }
}
