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
        /// The second half waits for this.
        var hold: DispatchSemaphore?
    }

    static let list = URL(string: "https://github.test/releases")!
    static var answers: [URL: Answer] = [:]
    /// Who each request said it was from, in order.
    static var authorizations: [String?] = []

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
        body: Any = "- Something.\n\n---\n\nFor macOS."
    ) -> [String: Any] {
        // As a synth's are, with its apps first.
        let names = ["-app.zip", "-app-linux-x86_64.tar.gz", "-linux-x86_64.tar.gz", ".pkg"].map {
            "\(plugin)-\(version)\($0)"
        }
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
        let answer = Self.answers[request.url!] ?? Answer(status: 404)
        var headers = answer.headers
        headers["Content-Length"] = "\(answer.body.count)"
        let response = HTTPURLResponse(
            url: request.url!, statusCode: answer.status, httpVersion: "HTTP/1.1", headerFields: headers)!
        client?.urlProtocol(self, didReceive: response, cacheStoragePolicy: .notAllowed)
        guard !answer.dropsHalfway else {
            client?.urlProtocol(self, didLoad: answer.body.prefix(answer.body.count / 2))
            client?.urlProtocol(self, didFailWithError: URLError(.networkConnectionLost))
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

    override func setUpWithError() throws {
        root = FileManager.default.temporaryDirectory.appending(path: UUID().uuidString)
        try FileManager.default.createDirectory(at: home, withIntermediateDirectories: true)
        GitHub.answers = [:]
        GitHub.authorizations = []
    }

    override func tearDownWithError() throws {
        try execute("/bin/chmod", "-R", "u+w", root.path)
        try FileManager.default.removeItem(at: root)
    }

    /// Accepts any signature unless told otherwise, since only a release has ours.
    func installer(
        token: String? = nil, trust: @escaping @Sendable (URL) throws -> Void = { _ in }
    ) -> Installer {
        Installer(list: GitHub.list, token: token, home: home, session: GitHub.session, trust: trust)
    }

    static func paths(_ plugin: String) -> [String] {
        ["VST3/\(plugin).vst3", "Components/\(plugin).component"]
    }

    /// Ad-hoc signed, as a build that nobody released is.
    func makeBundle(at bundle: URL, _ plugin: String, _ version: String, identifier: String? = nil) throws {
        let files = FileManager.default
        try files.createDirectory(at: bundle.appending(path: "Contents/MacOS"), withIntermediateDirectories: true)
        try files.copyItem(
            at: URL(filePath: "/usr/bin/true"), to: bundle.appending(path: "Contents/MacOS/\(plugin)"))
        var plist: [String: Any] = [
            "CFBundleIdentifier": identifier ?? "com.muchq.\(plugin.lowercased())",
            "CFBundleShortVersionString": version, "CFBundleVersion": version, "CFBundleExecutable": plugin,
            "CFBundlePackageType": "BNDL", "CFBundleName": plugin,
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
            plugin: plugin, version: Version(version)!, isBeta: false, changes: [], package: packageURL(plugin, version),
            size: 0)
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
