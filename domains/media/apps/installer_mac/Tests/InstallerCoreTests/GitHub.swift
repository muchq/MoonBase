import Foundation
import XCTest

@testable import InstallerCore

/// A stand-in for GitHub. Anything it wasn't given is a 404.
final class GitHub: URLProtocol {
    struct Answer {
        var status = 200
        var headers: [String: String] = [:]
        var body = Data()
        var dropsHalfway = false
        var failure = URLError.networkConnectionLost
        /// The second half waits for this.
        var hold: DispatchSemaphore?
    }

    static let list = URL(string: "https://github.test/releases")!
    static var answers: [URL: Answer] = [:]
    /// Who each request said it was from, in order.
    static var authorizations: [String?] = []
    static var requests: [URL?] = []

    static var session: URLSession {
        let configuration = URLSessionConfiguration.ephemeral
        configuration.protocolClasses = [GitHub.self]
        return URLSession(configuration: configuration)
    }

    static func page(_ number: Int) -> URL { URL(string: "\(list)?per_page=100&page=\(number)")! }

    /// Publishes releases, a page for each array.
    static func publish(_ pages: [[String: Any]]...) throws {
        for (index, releases) in pages.enumerated() {
            // The last page has a link too, as GitHub's does.
            let isLast = index + 1 == pages.count
            let link = "<\(page(isLast ? index : index + 2))>; rel=\"\(isLast ? "prev" : "next")\""
            answers[page(index + 1)] = Answer(
                headers: pages.count > 1 ? ["Link": link] : [:],
                body: try JSONSerialization.data(withJSONObject: releases))
        }
    }

    static func release(
        _ plugin: String, _ version: String, beta: Bool = false, draft: Bool = false, tag: String? = nil,
        body: Any = "- Something.\n\n---\n\nFor macOS.", isEffect: Bool = false
    ) -> [String: Any] {
        // A synth has apps too, which come first.
        let apps = isEffect ? [] : ["-app.zip", "-app-linux-x86_64.tar.gz"]
        let names = (apps + ["-linux-x86_64.tar.gz", ".pkg"]).map { "\(plugin)-\(version)\($0)" }
        return [
            "tag_name": tag ?? "\(plugin.lowercased())-v\(version)", "prerelease": beta, "draft": draft, "body": body,
            "assets": names.flatMap { [$0 + ".sha256", $0] }.map {
                ["name": $0, "browser_download_url": "https://github.test/\($0)", "size": 5_000_000]
            },
        ]
    }

    override class func canInit(with request: URLRequest) -> Bool { true }
    override class func canonicalRequest(for request: URLRequest) -> URLRequest { request }
    override func stopLoading() {}

    override func startLoading() {
        Self.authorizations.append(request.value(forHTTPHeaderField: "Authorization"))
        Self.requests.append(request.url)
        let answer = Self.answers[request.url!] ?? Answer(status: 404)
        var headers = answer.headers
        headers["Content-Length"] = "\(answer.body.count)"
        let response = HTTPURLResponse(
            url: request.url!, statusCode: answer.status, httpVersion: "HTTP/1.1", headerFields: headers)!
        client?.urlProtocol(self, didReceive: response, cacheStoragePolicy: .notAllowed)
        guard !answer.dropsHalfway else {
            client?.urlProtocol(self, didLoad: answer.body.prefix(answer.body.count / 2))
            client?.urlProtocol(self, didFailWithError: URLError(answer.failure))
            return
        }
        if let hold = answer.hold {
            client?.urlProtocol(self, didLoad: answer.body.prefix(answer.body.count / 2))
            DispatchQueue.global().async {
                hold.wait()
                self.client?.urlProtocol(self, didLoad: answer.body.dropFirst(answer.body.count / 2))
                self.client?.urlProtocolDidFinishLoading(self)
            }
            return
        }
        client?.urlProtocol(self, didLoad: answer.body)
        client?.urlProtocolDidFinishLoading(self)
    }
}

/// A Mac with nothing installed, whose home is a temporary folder.
class MacTestCase: XCTestCase {
    var root: URL!
    var home: URL { root.appending(path: "home") }
    var plugIns: URL { home.appending(path: "Library/Audio/Plug-Ins") }
    var applications: URL { home.appending(path: "Applications") }
    var sharedApplications: URL { root.appending(path: "shared") }
    /// This app, where it is running from.
    var itself: URL { applications.appending(path: "MuchQ Installer.app") }

    override func setUpWithError() throws {
        root = FileManager.default.temporaryDirectory.appending(path: UUID().uuidString)
        try FileManager.default.createDirectory(at: home, withIntermediateDirectories: true)
        GitHub.answers = [:]
        GitHub.authorizations = []
        GitHub.requests = []
    }

    override func tearDownWithError() throws {
        try execute("/bin/chmod", "-R", "u+w", root.path)
        try FileManager.default.removeItem(at: root)
    }

    /// Accepts any signature unless told otherwise, since only a release has ours.
    func installer(
        token: String? = nil, trust: @escaping @Sendable (URL) throws -> Void = { _ in },
        isOpen: @escaping @Sendable (String) -> Bool = { _ in false }
    ) -> Installer {
        Installer(
            list: GitHub.list, token: token, home: home, sharedApplications: sharedApplications, itself: itself,
            session: GitHub.session, trust: trust, isOpen: isOpen)
    }

    static func paths(_ plugin: String) -> [String] {
        ["VST3/\(plugin).vst3", "Components/\(plugin).component"]
    }

    /// Ad-hoc signed, as a build that nobody released is.
    func makeBundle(at bundle: URL, _ plugin: String, _ version: String, identifier: String? = nil, system: String = "26.0") throws {
        let files = FileManager.default
        try files.createDirectory(at: bundle.appending(path: "Contents/MacOS"), withIntermediateDirectories: true)
        try files.copyItem(
            at: URL(filePath: "/usr/bin/true"), to: bundle.appending(path: "Contents/MacOS/\(plugin)"))
        var plist: [String: Any] = [
            "CFBundleIdentifier": identifier ?? "com.muchq.\(plugin.lowercased())\(bundle.pathExtension == "app" ? ".app" : "")",
            "CFBundleShortVersionString": version, "CFBundleVersion": version, "CFBundleExecutable": plugin,
            "CFBundlePackageType": bundle.pathExtension == "app" ? "APPL" : "BNDL", "CFBundleName": plugin,
            "LSMinimumSystemVersion": system,
        ]
        if bundle.pathExtension == "component" { plist["AudioComponents"] = [["name": plugin]] }
        try PropertyListSerialization.data(fromPropertyList: plist, format: .xml, options: 0)
            .write(to: bundle.appending(path: "Contents/Info.plist"))
        try execute("/usr/bin/codesign", "--force", "--sign", "-", bundle.path)
    }

    /// Copied in by hand. The package puts them in the same place.
    func putInPlace(_ plugin: String, _ version: String, identifier: String? = nil) throws {
        for path in Self.paths(plugin) {
            try makeBundle(at: plugIns.appending(path: path), plugin, version, identifier: identifier)
        }
    }

    static func studioURL(_ version: String) -> URL { URL(string: "https://github.test/MuchQ-Studio-\(version).zip")! }

    /// MuchQ Studio, as scripts/plugin-package zips it. Returns its place in GitHub's list.
    func offerStudio(_ version: String, beta: Bool = true) throws -> [String: Any] {
        let work = root.appending(path: UUID().uuidString)
        let app = work.appending(path: "MuchQ-Studio.app")
        try makeBundle(at: app, "MuchQ-Studio", version, identifier: "com.muchq.studio")
        let zip = work.appending(path: "app.zip")
        try execute("/usr/bin/ditto", "-c", "-k", "--keepParent", app.path, zip.path)
        GitHub.answers[Self.studioURL(version)] = GitHub.Answer(body: try Data(contentsOf: zip))
        return [
            "tag_name": "studio-v\(version)", "prerelease": beta, "draft": false,
            "body": "- Songs.\n\n---\n\nFor macOS.",
            "assets": [
                "MuchQ-Studio-\(version)-linux-x86_64.tar.gz", "MuchQ-Studio-\(version)-linux-x86_64.tar.gz.sha256",
                "MuchQ-Studio-\(version).zip", "MuchQ-Studio-\(version).zip.sha256",
            ].map { ["name": $0, "browser_download_url": "https://github.test/\($0)", "size": 50_000_000] },
        ]
    }

    static func ownURL(_ version: String) -> URL { URL(string: "https://github.test/MuchQ-Installer-\(version).zip")! }

    /// This app, as scripts/plugin-package zips it. Returns its place in GitHub's list.
    func offerItself(
        _ version: String, beta: Bool = false, saying: String? = nil, identifier: String = "com.muchq.installer",
        system: String = "26.0"
    ) throws -> [String: Any] {
        let work = root.appending(path: UUID().uuidString)
        let app = work.appending(path: "MuchQ Installer.app")
        try makeBundle(at: app, "MuchQInstaller", saying ?? version, identifier: identifier, system: system)
        let zip = work.appending(path: "app.zip")
        try execute("/usr/bin/ditto", "-c", "-k", "--keepParent", app.path, zip.path)
        GitHub.answers[Self.ownURL(version)] = GitHub.Answer(body: try Data(contentsOf: zip))
        return [
            "tag_name": "installer_mac-v\(version)", "prerelease": beta, "draft": false,
            "body": "- Better.\n\n---\n\nFor macOS.",
            "assets": [
                "MuchQ-Installer-\(version).dmg", "MuchQ-Installer-\(version).dmg.sha256",
                "\(Self.ownURL(version).lastPathComponent).sha256", Self.ownURL(version).lastPathComponent,
            ].map {
                ["name": $0, "browser_download_url": "https://github.test/\($0)", "size": 2_000_000]
            },
        ]
    }

    /// Offers a package made as scripts/plugin-package does. `contents` changes what goes in it.
    func offer(_ plugin: String, _ version: String, contents: ((URL) throws -> Void)? = nil) async throws -> Release {
        let work = root.appending(path: UUID().uuidString)
        let payload = work.appending(path: "payload")
        for path in Self.paths(plugin) {
            try FileManager.default.createDirectory(
                at: payload.appending(path: path).deletingLastPathComponent(), withIntermediateDirectories: true)
        }
        if let contents {
            try contents(payload)
        } else {
            for path in Self.paths(plugin) { try makeBundle(at: payload.appending(path: path), plugin, version) }
        }
        let component = work.appending(path: "\(plugin).pkg")
        let package = work.appending(path: "out.pkg")
        try execute(
            "/usr/bin/pkgbuild", "--root", payload.path, "--identifier", "test.pkg", "--version", version,
            "--install-location", "/Library/Audio/Plug-Ins", component.path)
        try execute("/usr/bin/productbuild", "--package", component.path, package.path)
        GitHub.answers[packageURL(plugin, version)] = GitHub.Answer(body: try Data(contentsOf: package))
        return Release(
            plugin: plugin, version: Version(version)!, isBeta: false, changes: [],
            package: Download(url: packageURL(plugin, version), size: 5_000_000), app: nil)
    }

    /// The same with an app, zipped as scripts/plugin-package does.
    func offerSynth(_ plugin: String, _ version: String, identifier: String? = nil) async throws -> Release {
        let release = try await offer(plugin, version)
        let work = root.appending(path: UUID().uuidString)
        let app = work.appending(path: "\(plugin).app")
        try makeBundle(at: app, plugin, version, identifier: identifier)
        let zip = work.appending(path: "app.zip")
        try execute("/usr/bin/ditto", "-c", "-k", "--keepParent", app.path, zip.path)
        GitHub.answers[appURL(plugin, version)] = GitHub.Answer(body: try Data(contentsOf: zip))
        return Release(
            plugin: plugin, version: release.version, isBeta: false, changes: [], package: release.package,
            app: Download(url: appURL(plugin, version), size: 5_000_000))
    }

    func appURL(_ plugin: String, _ version: String) -> URL {
        URL(string: "https://github.test/\(plugin)-\(version)-app.zip")!
    }

    func packageURL(_ plugin: String, _ version: String) -> URL {
        URL(string: "https://github.test/\(plugin)-\(version).pkg")!
    }

    /// Every file in the player's home, by path.
    func everything() throws -> [String: Data] {
        var found: [String: Data] = [:]
        for path in try FileManager.default.subpathsOfDirectory(atPath: home.path) {
            found[path] = try? Data(contentsOf: home.appending(path: path))
        }
        return found
    }
}

extension Release {
    /// Of one that isn't Studio.
    var packageURL: URL { package!.url }
}

func assertThrows(
    _ expected: InstallerError? = nil, file: StaticString = #filePath, line: UInt = #line,
    _ body: () async throws -> Void
) async {
    do {
        try await body()
        XCTFail("didn't throw", file: file, line: line)
    } catch {
        if let expected { XCTAssertEqual(error as? InstallerError, expected, "\(error)", file: file, line: line) }
    }
}
