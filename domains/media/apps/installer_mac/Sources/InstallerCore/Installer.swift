import Foundation

/// What is on this Mac of one plug-in.
struct InstalledCopy: Equatable, Sendable {
    var vst3: Version?
    var audioUnit: Version?
    /// Of both formats, in bytes.
    var size: Int64 = 0
}

/// What the window shows for one plug-in.
public struct Plugin: Equatable, Sendable {
    public let name: String
    let copy: InstalledCopy
    /// The newest version on the channel, which may be older than the one installed.
    public let offered: Release?

    var vst3: Version? { copy.vst3 }
    var audioUnit: Version? { copy.audioUnit }
    var onDisk: Int64 { copy.size }

    /// The older of its two formats, if they differ.
    public var installed: Version? { versions.min() }

    /// Whether installing the offered version would change anything, and take neither format back.
    var canInstall: Bool {
        guard let offered else { return false }
        return versions.allSatisfy { $0 <= offered.version }
            && (versions.count < Format.allCases.count || versions.contains { $0 < offered.version })
    }

    var versions: [Version] { [vst3, audioUnit].compactMap(\.self) }
}

/// Where an install has got to, in order.
public enum Step: Comparable, Sendable {
    /// How much of it has arrived, from 0 to 1.
    case downloading(Double)
    case installing
}

enum InstallerError: LocalizedError, Equatable {
    case refused(status: Int)
    case unpackable(String)
    case untrusted(String)
    case notAsOffered(String)
    case older(String)
    case notOurs(String)
    case cannotChange(reason: String)

    public var errorDescription: String? {
        switch self {
        case .refused(let status): "GitHub refused the request (\(status)). Try again later."
        case .unpackable(let name):
            "\(name) couldn't be unpacked. The download may be damaged, or the disk full."
        case .untrusted(let name):
            "The download of \(name) isn't signed by MuchQ and notarized by Apple, so it wasn't installed."
        case .notAsOffered(let name): "The download isn't the version of \(name) it was offered as."
        case .older(let name): "A newer version of \(name) is already installed."
        case .notOurs(let path): "\(path) doesn't look like a MuchQ plug-in, so it was left alone. To install ours, move it out of that folder first."
        case .cannotChange(let reason):
            "The plug-in folder can't be changed (\(reason)). Check that you can write to ~/Library/Audio/Plug-Ins, and that all of it is on one disk."
        }
    }
}

struct Installer: Sendable {
    /// In the player's home, so it needs no password. The packages use it too.
    static let folder = "Library/Audio/Plug-Ins"

    private let list: URL
    private let token: String?
    private let plugIns: URL
    private let session: URLSession
    private let trust: @Sendable (URL) throws -> Void

    init() {
        self.init(
            list: URL(string: "https://api.github.com/repos/muchq/MoonBase/releases")!,
            token: ProcessInfo.processInfo.environment["GITHUB_TOKEN"],
            home: .homeDirectory, session: .shared)
    }

    init(
        list: URL, token: String? = nil, home: URL, session: URLSession,
        trust: @escaping @Sendable (URL) throws -> Void = { try Trust.check($0) }
    ) {
        self.list = list
        self.token = token
        self.plugIns = home.appending(path: Self.folder)
        self.session = session
        self.trust = trust
    }

    /// Every version of every plug-in.
    func releases() async throws -> [Release] {
        let decoder = JSONDecoder()
        decoder.keyDecodingStrategy = .convertFromSnakeCase
        var found: [Release] = []
        // Most releases in the repository are other apps', so ours can be on any page.
        for page in 1... {
            let url = list.appending(queryItems: [
                URLQueryItem(name: "per_page", value: "100"), URLQueryItem(name: "page", value: "\(page)"),
            ])
            var request = URLRequest(url: url)
            if let token { request.setValue("Bearer \(token)", forHTTPHeaderField: "Authorization") }
            let (data, response) = try await session.data(for: request)
            let answer = try accepted(response)
            found += try decoder.decode([GitHubRelease].self, from: data).compactMap(Release.init)
            guard answer.value(forHTTPHeaderField: "Link")?.contains("rel=\"next\"") == true else { break }
        }
        return found
    }

    func plugins(from releases: [Release], on channel: Channel, copies: [String: InstalledCopy]) -> [Plugin] {
        Dictionary(grouping: releases, by: \.plugin).map { name, releases in
            let offered = releases.filter { channel == .beta || !$0.isBeta }.max { $0.version < $1.version }
            return Plugin(name: name, copy: copies[name] ?? InstalledCopy(), offered: offered)
        }.sorted { $0.name < $1.name }
    }

    /// Reads all of its files, to measure them.
    func copy(of plugin: String) -> InstalledCopy {
        // Someone else's bundle counts as not installed. Installing says why it can't.
        let installed = (try? installedVersions(of: plugin)) ?? [:]
        return InstalledCopy(
            vst3: installed[.vst3], audioUnit: installed[.component],
            size: installed.keys.map { sizeOnDisk(plugIns.appending(path: $0.path(plugin))) }.reduce(0, +))
    }

    /// One for each plug-in in the releases.
    func copies(of releases: [Release]) -> [String: InstalledCopy] {
        Dictionary(uniqueKeysWithValues: Set(releases.map(\.plugin)).map { ($0, copy(of: $0)) })
    }

    /// Installs or updates both formats, or changes nothing. Reports each step from any thread.
    func install(_ release: Release, report: @escaping @Sendable (Step) -> Void = { _ in }) async throws {
        let stage = try makeStage()
        defer { try? FileManager.default.removeItem(at: stage) }

        let (download, response) = try await session.download(
            from: release.package, delegate: DownloadWatcher { report(.downloading($0)) })
        report(.installing)
        let package = stage.appending(path: "download.pkg")
        try FileManager.default.moveItem(at: download, to: package)
        _ = try accepted(response)
        let expanded = stage.appending(path: "expanded")
        do {
            try execute("/usr/sbin/pkgutil", "--expand-full", package.path, expanded.path)
        } catch {
            throw InstallerError.unpackable(release.plugin)
        }

        let payload = expanded.appending(path: "\(release.plugin).pkg/Payload")
        for format in Format.allCases {
            let bundle = payload.appending(path: format.path(release.plugin))
            do { try trust(bundle) } catch { throw InstallerError.untrusted(release.plugin) }
            guard let found = Identity(of: bundle), found.identifier == identifier(of: release.plugin),
                found.version == release.version, found.isAudioUnit == (format == .component)
            else { throw InstallerError.notAsOffered(release.plugin) }
        }
        guard try installedVersions(of: release.plugin).values.allSatisfy({ $0 <= release.version }) else {
            throw InstallerError.older(release.plugin)
        }
        try move(
            Format.allCases.map { format in
                let path = format.path(release.plugin)
                return (payload.appending(path: path), plugIns.appending(path: path))
            })
    }

    /// Removes both formats, or changes nothing. Presets stay.
    func remove(_ plugin: String) throws {
        _ = try installedVersions(of: plugin)
        let stage = try makeStage()
        defer { try? FileManager.default.removeItem(at: stage) }
        try move(
            Format.allCases.map { format in
                let path = format.path(plugin)
                return (plugIns.appending(path: path), stage.appending(path: path))
            }.filter { exists($0.0) })
    }

    /// One for each format present. Throws if one of them isn't ours.
    private func installedVersions(of plugin: String) throws -> [Format: Version] {
        var versions: [Format: Version] = [:]
        for format in Format.allCases {
            let bundle = plugIns.appending(path: format.path(plugin))
            guard exists(bundle) else { continue }
            guard let found = Identity(of: bundle), found.identifier == identifier(of: plugin) else {
                throw InstallerError.notOurs(bundle.path)
            }
            versions[format] = found.version
        }
        return versions
    }

    /// On the same disk as the plug-in folder, so that moving between them is a rename.
    private func makeStage() throws -> URL {
        try FileManager.default.createDirectory(at: plugIns, withIntermediateDirectories: true)
        return try FileManager.default.url(
            for: .itemReplacementDirectory, in: .userDomainMask, appropriateFor: plugIns, create: true)
    }
}

private enum Format: CaseIterable {
    case vst3, component

    func path(_ plugin: String) -> String {
        switch self {
        case .vst3: "VST3/\(plugin).vst3"
        case .component: "Components/\(plugin).component"
        }
    }
}

private struct Identity {
    let identifier: String
    let version: Version
    /// The formats share an identifier, but only this one lists its audio components.
    let isAudioUnit: Bool

    /// Nil for a link too, which could point at anything by the time it is loaded.
    /// Not `Bundle`, which remembers what was at a path before.
    init?(of bundle: URL) {
        guard (try? bundle.resourceValues(forKeys: [.isSymbolicLinkKey]).isSymbolicLink) == false,
            let data = try? Data(contentsOf: bundle.appending(path: "Contents/Info.plist")),
            let plist = try? PropertyListSerialization.propertyList(from: data, format: nil) as? [String: Any],
            let identifier = plist["CFBundleIdentifier"] as? String,
            let version = Version(plist["CFBundleShortVersionString"] as? String ?? "")
        else { return nil }
        self.identifier = identifier
        self.version = version
        self.isAudioUnit = plist["AudioComponents"] != nil
    }
}

private func identifier(of plugin: String) -> String { "com.muchq.\(plugin.lowercased())" }

private func sizeOnDisk(_ bundle: URL) -> Int64 {
    let files = FileManager.default.enumerator(at: bundle, includingPropertiesForKeys: [.totalFileAllocatedSizeKey])
    return (files?.allObjects ?? []).reduce(0) { total, file in
        let size = try? (file as? URL)?.resourceValues(forKeys: [.totalFileAllocatedSizeKey]).totalFileAllocatedSize
        return total + Int64(size ?? 0)
    }
}

/// A download that is awaited doesn't tell its delegate how far it is, but its task's progress does.
private final class DownloadWatcher: NSObject, URLSessionTaskDelegate, @unchecked Sendable {
    private let report: @Sendable (Double) -> Void
    private var observation: NSKeyValueObservation?

    init(report: @escaping @Sendable (Double) -> Void) { self.report = report }

    func urlSession(_ session: URLSession, didCreateTask task: URLSessionTask) {
        observation = task.progress.observe(\.fractionCompleted) { [report] progress, _ in
            report(progress.fractionCompleted)
        }
    }
}

private func exists(_ url: URL) -> Bool { FileManager.default.fileExists(atPath: url.path) }

private func accepted(_ response: URLResponse) throws -> HTTPURLResponse {
    guard let response = response as? HTTPURLResponse else { throw URLError(.badServerResponse) }
    guard response.statusCode == 200 else { throw InstallerError.refused(status: response.statusCode) }
    return response
}

/// Does every move or none. What was at a destination ends up at its source.
private func move(_ moves: [(from: URL, to: URL)]) throws {
    var done: [(from: URL, to: URL, flags: Int32)] = []
    do {
        for (from, to) in moves {
            try FileManager.default.createDirectory(
                at: to.deletingLastPathComponent(), withIntermediateDirectories: true)
            let flags = exists(to) ? RENAME_SWAP : RENAME_EXCL
            try rename(from, to, flags)
            done.append((from, to, flags))
        }
    } catch {
        for (from, to, flags) in done.reversed() { try? rename(to, from, flags) }
        throw error
    }
}

private func rename(_ from: URL, _ to: URL, _ flags: Int32) throws {
    guard renamex_np(from.path, to.path, UInt32(flags)) == 0 else {
        throw InstallerError.cannotChange(reason: String(cString: strerror(errno)))
    }
}
